/* Detached leaf construction with deterministic physical identities. */
#include "page_table.h"
#include <kernul/arch.h>
#include <kernul/errors.h>
#include <kernul/mm.h>
#include <assert.h>

#define TABLE_FRAME MM_PAGE_SIZE
#define DATA_FRAME (2 * MM_PAGE_SIZE)
#define DIRECTORY_FRAME (3 * MM_PAGE_SIZE)
#define PDPT_FRAME (4 * MM_PAGE_SIZE)
#define PML4_FRAME (5 * MM_PAGE_SIZE)
#define WIDTH_LIMIT (UINT64_C(1) << ARCH_SUPPORTED_PHYS_BITS)

/* Owned by this sequential hosted fixture. Every view access is counted. */
static _Alignas(MM_PAGE_SIZE) u64 table[ARCH_LEAF_ENTRY_COUNT];
static _Alignas(MM_PAGE_SIZE) u64 directory[ARCH_PAGE_DIRECTORY_ENTRY_COUNT];
static _Alignas(MM_PAGE_SIZE) u64 pdpt[ARCH_PDPT_ENTRY_COUNT];
static _Alignas(MM_PAGE_SIZE) u64 pml4[ARCH_PML4_ENTRY_COUNT];
static phys_addr_t pml4_address = PML4_FRAME;
static phys_addr_t pdpt_address = PDPT_FRAME;
static phys_addr_t table_address = TABLE_FRAME;
static phys_addr_t last_view;
static phys_addr_t directory_address = DIRECTORY_FRAME;
static u8 data[MM_PAGE_SIZE];
static unsigned view_calls;

void *arch_phys_page_view(phys_addr_t frame)
{
    ++view_calls;
    last_view = frame;
    if (frame == pml4_address)
        return pml4;
    if (frame == pdpt_address)
        return pdpt;
    if (frame == directory_address)
        return directory;
    if (frame == DATA_FRAME)
        return data;
    assert(frame == table_address);
    return table;
}

enum entry_change { INSTALL, CLEAR };

static void verify_leaf_call(enum entry_change change, phys_addr_t parent, size_t slot,
                             phys_addr_t child, kern_err_t status, unsigned expected_views)
{
    u64 expected[ARCH_LEAF_ENTRY_COUNT];
    u8 original[MM_PAGE_SIZE];
    unsigned before = view_calls;
    __builtin_memcpy(original, data, sizeof(data));
    __builtin_memcpy(expected, table, sizeof(table));
    if (status == KERN_OK)
        expected[slot] = change == INSTALL ? child | UINT64_C(0x8000000000000003) : 0;

    kern_err_t result = change == INSTALL ? arch_page_table_install_leaf(parent, slot, child)
                                          : arch_page_table_clear_leaf(parent, slot, child);
    assert(result == status);
    assert(view_calls == before + expected_views);
    if (expected_views == 1)
        assert(last_view == parent);
    assert(__builtin_memcmp(table, expected, sizeof(table)) == 0);
    assert(__builtin_memcmp(data, original, sizeof(data)) == 0);
}

static void verify_leaf(void)
{
    const size_t last = ARCH_LEAF_ENTRY_COUNT - 1;
    const phys_addr_t highest = WIDTH_LIMIT - MM_PAGE_SIZE;
    verify_leaf_call(INSTALL, TABLE_FRAME, 0, DATA_FRAME, KERN_OK, 1);
    verify_leaf_call(INSTALL, TABLE_FRAME, last, DATA_FRAME, KERN_OK, 1);
    verify_leaf_call(INSTALL, TABLE_FRAME, 0, DATA_FRAME, KERN_EINVAL, 1);
    verify_leaf_call(CLEAR, TABLE_FRAME, 0, DATA_FRAME, KERN_OK, 1);
    verify_leaf_call(CLEAR, TABLE_FRAME, 0, DATA_FRAME, KERN_EINVAL, 1);
    verify_leaf_call(CLEAR, TABLE_FRAME, last, highest, KERN_EINVAL, 1);
    verify_leaf_call(CLEAR, TABLE_FRAME, last, DATA_FRAME, KERN_OK, 1);

    const phys_addr_t invalid[] = {0, TABLE_FRAME + 1, WIDTH_LIMIT};
    for (enum entry_change change = INSTALL; change <= CLEAR; ++change) {
        verify_leaf_call(change, TABLE_FRAME, ARCH_LEAF_ENTRY_COUNT, DATA_FRAME, KERN_EINVAL, 0);
        for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
            verify_leaf_call(change, invalid[i], 2, DATA_FRAME, KERN_EINVAL, 0);
            verify_leaf_call(change, TABLE_FRAME, 2, invalid[i], KERN_EINVAL, 0);
        }
        verify_leaf_call(change, TABLE_FRAME, 2, TABLE_FRAME, KERN_EINVAL, 0);
        table[2] = 1;
        verify_leaf_call(change, TABLE_FRAME, 2, DATA_FRAME, KERN_EINVAL, 1);
        table[2] = 2;
        verify_leaf_call(change, TABLE_FRAME, 2, DATA_FRAME, KERN_EINVAL, 1);
    }

    /* Missing XD, missing RW, extra User, Accessed and Dirty respectively. */
    const u64 wrong_flags[] = {
        UINT64_C(0x3), UINT64_C(0x8000000000000001), UINT64_C(0x8000000000000007),
        UINT64_C(0x8000000000000023), UINT64_C(0x8000000000000043),
    };
    for (size_t i = 0; i < sizeof(wrong_flags) / sizeof(wrong_flags[0]); ++i) {
        table[2] = DATA_FRAME | wrong_flags[i];
        verify_leaf_call(CLEAR, TABLE_FRAME, 2, DATA_FRAME, KERN_EINVAL, 1);
    }

    verify_leaf_call(INSTALL, TABLE_FRAME, 1, highest, KERN_OK, 1);
    verify_leaf_call(CLEAR, TABLE_FRAME, 1, highest, KERN_OK, 1);
    table_address = highest;
    __builtin_memset(table, 0, sizeof(table));
    verify_leaf_call(INSTALL, highest, 0, DATA_FRAME, KERN_OK, 1);
    verify_leaf_call(CLEAR, highest, 0, DATA_FRAME, KERN_OK, 1);
    table_address = TABLE_FRAME;
}

static void verify_permission_call(enum entry_change change, size_t slot,
                                   arch_leaf_permission_t permission, u64 flags,
                                   kern_err_t status, unsigned views)
{
    u64 expected[ARCH_LEAF_ENTRY_COUNT];
    u8 original[MM_PAGE_SIZE];
    unsigned before = view_calls;
    __builtin_memcpy(expected, table, sizeof(table));
    __builtin_memcpy(original, data, sizeof(data));
    if (status == KERN_OK)
        expected[slot] = change == INSTALL ? DATA_FRAME | flags : 0;

    kern_err_t result;
    if (change == INSTALL)
        result = arch_page_table_install_leaf_with_permissions(TABLE_FRAME, slot, DATA_FRAME, permission);
    else
        result = arch_page_table_clear_leaf_with_permissions(TABLE_FRAME, slot, DATA_FRAME, permission);
    assert(result == status);
    assert(view_calls == before + views);
    if (views)
        assert(last_view == TABLE_FRAME);
    assert(__builtin_memcmp(table, expected, sizeof(table)) == 0);
    assert(__builtin_memcmp(data, original, sizeof(data)) == 0);
}

static void verify_permissions(void)
{
    const struct {
        arch_leaf_permission_t mode;
        u64 flags;
    } cases[] = {
        { ARCH_LEAF_SUPERVISOR_RX, UINT64_C(0x1) },
        { ARCH_LEAF_SUPERVISOR_RO_XD, UINT64_C(0x8000000000000001) },
        { ARCH_LEAF_SUPERVISOR_RW_XD, UINT64_C(0x8000000000000003) },
    };
    const size_t count = sizeof(cases) / sizeof(cases[0]);
    const size_t last = ARCH_LEAF_ENTRY_COUNT - 1;
    const arch_leaf_permission_t invalid[] = {
        (arch_leaf_permission_t)-1, (arch_leaf_permission_t)3
    };
    const u64 extra_bits[] = {UINT64_C(4), UINT64_C(0x20), UINT64_C(0x40)};
    for (size_t i = 0; i < count; ++i) {
        arch_leaf_permission_t mode = cases[i].mode;
        u64 flags = cases[i].flags;
        verify_permission_call(INSTALL, 0, mode, flags, KERN_OK, 1);
        verify_permission_call(INSTALL, last, mode, flags, KERN_OK, 1);
        verify_permission_call(INSTALL, last, mode, flags, KERN_EINVAL, 1);
        for (size_t j = 0; j < count; ++j) {
            if (j != i)
                verify_permission_call(CLEAR, last, cases[j].mode, 0, KERN_EINVAL, 1);
        }
        for (size_t j = 0; j < sizeof(invalid) / sizeof(invalid[0]); ++j) {
            verify_permission_call(INSTALL, 1, invalid[j], 0, KERN_EINVAL, 0);
            verify_permission_call(CLEAR, last, invalid[j], 0, KERN_EINVAL, 0);
        }
        for (size_t j = 0; j < sizeof(extra_bits) / sizeof(extra_bits[0]); ++j) {
            table[1] = DATA_FRAME | flags | extra_bits[j];
            verify_permission_call(CLEAR, 1, mode, 0, KERN_EINVAL, 1);
        }
        table[1] = 0;
        verify_permission_call(CLEAR, 0, mode, flags, KERN_OK, 1);
        verify_permission_call(CLEAR, last, mode, flags, KERN_OK, 1);
    }
}

static void verify_directory_call(enum entry_change change, phys_addr_t parent, size_t slot,
                                  phys_addr_t child,
                                  kern_err_t status, unsigned expected_views)
{
    u64 expected[ARCH_PAGE_DIRECTORY_ENTRY_COUNT];
    u64 child_before[ARCH_LEAF_ENTRY_COUNT];
    u8 data_before[MM_PAGE_SIZE];
    __builtin_memcpy(data_before, data, sizeof(data));
    __builtin_memcpy(expected, directory, sizeof(expected));
    __builtin_memcpy(child_before, table, sizeof(child_before));
    unsigned calls = view_calls;
    if (status == KERN_OK)
        expected[slot] = change == INSTALL ? child | UINT64_C(0x3) : 0;

    kern_err_t result = change == INSTALL ? arch_page_directory_install_table(parent, slot, child)
                                          : arch_page_directory_clear_table(parent, slot, child);
    assert(result == status);
    assert(view_calls == calls + expected_views);
    if (expected_views == 1)
        assert(last_view == parent);
    assert(__builtin_memcmp(data, data_before, sizeof(data)) == 0);
    assert(__builtin_memcmp(directory, expected, sizeof(expected)) == 0);
    assert(__builtin_memcmp(table, child_before, sizeof(child_before)) == 0);
}

static void verify_directory(void)
{
    const phys_addr_t highest = WIDTH_LIMIT - MM_PAGE_SIZE;
    const size_t count = ARCH_PAGE_DIRECTORY_ENTRY_COUNT;
    __builtin_memset(table, 0, sizeof(table));
    verify_leaf_call(INSTALL, TABLE_FRAME, ARCH_LEAF_ENTRY_COUNT - 1, DATA_FRAME, KERN_OK, 1);
    verify_directory_call(INSTALL, DIRECTORY_FRAME, 0, TABLE_FRAME, KERN_OK, 1);
    verify_directory_call(INSTALL, DIRECTORY_FRAME, count - 1, TABLE_FRAME, KERN_OK, 1);
    verify_directory_call(CLEAR, DIRECTORY_FRAME, 0, TABLE_FRAME, KERN_OK, 1);
    verify_directory_call(CLEAR, DIRECTORY_FRAME, 0, TABLE_FRAME, KERN_EINVAL, 1);
    verify_directory_call(CLEAR, DIRECTORY_FRAME, count - 1, highest, KERN_EINVAL, 1);
    verify_directory_call(CLEAR, DIRECTORY_FRAME, count - 1, TABLE_FRAME, KERN_OK, 1);
    verify_directory_call(INSTALL, DIRECTORY_FRAME, 1, highest, KERN_OK, 1);
    verify_directory_call(CLEAR, DIRECTORY_FRAME, 1, highest, KERN_OK, 1);
    verify_directory_call(INSTALL, DIRECTORY_FRAME, count, TABLE_FRAME, KERN_EINVAL, 0);
    verify_directory_call(CLEAR, DIRECTORY_FRAME, count, TABLE_FRAME, KERN_EINVAL, 0);

    const phys_addr_t invalid[] = {0, DIRECTORY_FRAME + 1, WIDTH_LIMIT};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        verify_directory_call(INSTALL, invalid[i], 2, TABLE_FRAME, KERN_EINVAL, 0);
        verify_directory_call(CLEAR, invalid[i], 2, TABLE_FRAME, KERN_EINVAL, 0);
        verify_directory_call(INSTALL, DIRECTORY_FRAME, 2, invalid[i], KERN_EINVAL, 0);
        verify_directory_call(CLEAR, DIRECTORY_FRAME, 2, invalid[i], KERN_EINVAL, 0);
    }
    verify_directory_call(INSTALL, DIRECTORY_FRAME, 2, DIRECTORY_FRAME, KERN_EINVAL, 0);
    verify_directory_call(CLEAR, DIRECTORY_FRAME, 2, DIRECTORY_FRAME, KERN_EINVAL, 0);
    directory[0] = 1;
    verify_directory_call(INSTALL, DIRECTORY_FRAME, 0, TABLE_FRAME, KERN_EINVAL, 1);
    verify_directory_call(CLEAR, DIRECTORY_FRAME, 0, TABLE_FRAME, KERN_EINVAL, 1);
    directory[2] = 2;
    verify_directory_call(INSTALL, DIRECTORY_FRAME, 2, TABLE_FRAME, KERN_EINVAL, 1);
    verify_directory_call(CLEAR, DIRECTORY_FRAME, 2, TABLE_FRAME, KERN_EINVAL, 1);

    directory[2] = TABLE_FRAME | UINT64_C(1);
    verify_directory_call(CLEAR, DIRECTORY_FRAME, 2, TABLE_FRAME, KERN_EINVAL, 1);
    directory[2] = TABLE_FRAME | UINT64_C(7);
    verify_directory_call(CLEAR, DIRECTORY_FRAME, 2, TABLE_FRAME, KERN_EINVAL, 1);

    directory_address = highest;
    __builtin_memset(directory, 0, sizeof(directory));
    verify_directory_call(INSTALL, highest, 0, TABLE_FRAME, KERN_OK, 1);
    verify_directory_call(CLEAR, highest, 0, TABLE_FRAME, KERN_OK, 1);
}

static void verify_pdpt_call(enum entry_change change, phys_addr_t parent, size_t slot,
                             phys_addr_t child,
                             kern_err_t status, unsigned expected_views)
{
    u64 expected[ARCH_PDPT_ENTRY_COUNT];
    u64 directory_before[ARCH_PAGE_DIRECTORY_ENTRY_COUNT];
    u64 leaf_before[ARCH_LEAF_ENTRY_COUNT];
    u8 data_before[MM_PAGE_SIZE];
    __builtin_memcpy(expected, pdpt, sizeof(expected));
    __builtin_memcpy(directory_before, directory, sizeof(directory));
    __builtin_memcpy(leaf_before, table, sizeof(table));
    __builtin_memcpy(data_before, data, sizeof(data));
    if (status == KERN_OK)
        expected[slot] = change == INSTALL ? child | UINT64_C(0x3) : 0;

    unsigned before = view_calls;
    kern_err_t result = change == INSTALL ? arch_pdpt_install_directory(parent, slot, child)
                                          : arch_pdpt_clear_directory(parent, slot, child);
    assert(result == status);
    assert(view_calls == before + expected_views);
    if (expected_views == 1)
        assert(last_view == parent);
    assert(__builtin_memcmp(pdpt, expected, sizeof(pdpt)) == 0);
    assert(__builtin_memcmp(directory, directory_before, sizeof(directory)) == 0);
    assert(__builtin_memcmp(table, leaf_before, sizeof(table)) == 0);
    assert(__builtin_memcmp(data, data_before, sizeof(data)) == 0);
}

static void verify_pdpt(void)
{
    const phys_addr_t highest = WIDTH_LIMIT - MM_PAGE_SIZE;
    directory_address = DIRECTORY_FRAME;
    __builtin_memset(directory, 0, sizeof(directory));
    __builtin_memset(table, 0, sizeof(table));
    verify_leaf_call(INSTALL, TABLE_FRAME, ARCH_LEAF_ENTRY_COUNT - 1, DATA_FRAME, KERN_OK, 1);
    verify_directory_call(INSTALL, directory_address, ARCH_PAGE_DIRECTORY_ENTRY_COUNT - 1,
                          TABLE_FRAME, KERN_OK, 1);

    verify_pdpt_call(INSTALL, pdpt_address, 0, directory_address, KERN_OK, 1);
    verify_pdpt_call(INSTALL, pdpt_address, ARCH_PDPT_ENTRY_COUNT - 1, directory_address, KERN_OK, 1);
    verify_pdpt_call(CLEAR, pdpt_address, 0, directory_address, KERN_OK, 1);
    verify_pdpt_call(CLEAR, pdpt_address, 0, directory_address, KERN_EINVAL, 1);
    verify_pdpt_call(CLEAR, pdpt_address, ARCH_PDPT_ENTRY_COUNT - 1, highest, KERN_EINVAL, 1);
    verify_pdpt_call(CLEAR, pdpt_address, ARCH_PDPT_ENTRY_COUNT - 1, directory_address, KERN_OK, 1);
    verify_pdpt_call(INSTALL, pdpt_address, ARCH_PDPT_ENTRY_COUNT, directory_address, KERN_EINVAL, 0);
    verify_pdpt_call(CLEAR, pdpt_address, ARCH_PDPT_ENTRY_COUNT, directory_address, KERN_EINVAL, 0);
    const phys_addr_t invalid[] = {0, DIRECTORY_FRAME + 1, WIDTH_LIMIT};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        verify_pdpt_call(INSTALL, invalid[i], 2, directory_address, KERN_EINVAL, 0);
        verify_pdpt_call(CLEAR, invalid[i], 2, directory_address, KERN_EINVAL, 0);
        verify_pdpt_call(INSTALL, pdpt_address, 2, invalid[i], KERN_EINVAL, 0);
        verify_pdpt_call(CLEAR, pdpt_address, 2, invalid[i], KERN_EINVAL, 0);
    }
    verify_pdpt_call(INSTALL, pdpt_address, 2, pdpt_address, KERN_EINVAL, 0);
    verify_pdpt_call(CLEAR, pdpt_address, 2, pdpt_address, KERN_EINVAL, 0);
    pdpt[2] = 1;
    verify_pdpt_call(INSTALL, pdpt_address, 2, directory_address, KERN_EINVAL, 1);
    verify_pdpt_call(CLEAR, pdpt_address, 2, directory_address, KERN_EINVAL, 1);
    pdpt[2] = 2;
    verify_pdpt_call(INSTALL, pdpt_address, 2, directory_address, KERN_EINVAL, 1);
    verify_pdpt_call(CLEAR, pdpt_address, 2, directory_address, KERN_EINVAL, 1);

    pdpt[2] = directory_address | UINT64_C(1);
    verify_pdpt_call(CLEAR, pdpt_address, 2, directory_address, KERN_EINVAL, 1);
    pdpt[2] = directory_address | UINT64_C(7);
    verify_pdpt_call(CLEAR, pdpt_address, 2, directory_address, KERN_EINVAL, 1);

    /* Rebind the fixture to exercise each role at the physical-width limit. */
    directory_address = highest;
    verify_pdpt_call(INSTALL, pdpt_address, 1, highest, KERN_OK, 1);
    verify_pdpt_call(CLEAR, pdpt_address, 1, highest, KERN_OK, 1);
    directory_address = DIRECTORY_FRAME;
    pdpt_address = highest;
    __builtin_memset(pdpt, 0, sizeof(pdpt));
    verify_pdpt_call(INSTALL, highest, 0, directory_address, KERN_OK, 1);
    verify_pdpt_call(CLEAR, highest, 0, directory_address, KERN_OK, 1);
}

static void verify_pml4_call(enum entry_change change, phys_addr_t parent, size_t slot, phys_addr_t child,
                             kern_err_t status, unsigned expected_views)
{
    u64 expected[ARCH_PML4_ENTRY_COUNT];
    u64 pdpt_before[ARCH_PDPT_ENTRY_COUNT];
    u64 directory_before[ARCH_PAGE_DIRECTORY_ENTRY_COUNT];
    u64 leaf_before[ARCH_LEAF_ENTRY_COUNT];
    u8 data_before[MM_PAGE_SIZE];
    __builtin_memcpy(expected, pml4, sizeof(expected));
    __builtin_memcpy(pdpt_before, pdpt, sizeof(pdpt));
    __builtin_memcpy(directory_before, directory, sizeof(directory));
    __builtin_memcpy(leaf_before, table, sizeof(table));
    __builtin_memcpy(data_before, data, sizeof(data));
    if (status == KERN_OK)
        expected[slot] = change == INSTALL ? child | UINT64_C(0x3) : 0;

    unsigned before = view_calls;
    kern_err_t result = change == INSTALL ? arch_pml4_install_pdpt(parent, slot, child)
                                          : arch_pml4_clear_pdpt(parent, slot, child);
    assert(result == status);
    assert(view_calls == before + expected_views);
    if (expected_views == 1)
        assert(last_view == parent);
    assert(__builtin_memcmp(pml4, expected, sizeof(pml4)) == 0);
    assert(__builtin_memcmp(pdpt, pdpt_before, sizeof(pdpt)) == 0);
    assert(__builtin_memcmp(directory, directory_before, sizeof(directory)) == 0);
    assert(__builtin_memcmp(table, leaf_before, sizeof(table)) == 0);
    assert(__builtin_memcmp(data, data_before, sizeof(data)) == 0);
}

static void verify_pml4(void)
{
    const phys_addr_t highest = WIDTH_LIMIT - MM_PAGE_SIZE;
    pdpt_address = PDPT_FRAME;
    __builtin_memset(pdpt, 0, sizeof(pdpt));
    __builtin_memset(directory, 0, sizeof(directory));
    __builtin_memset(table, 0, sizeof(table));
    verify_leaf_call(INSTALL, TABLE_FRAME, ARCH_LEAF_ENTRY_COUNT - 1, DATA_FRAME, KERN_OK, 1);
    verify_directory_call(INSTALL, directory_address, ARCH_PAGE_DIRECTORY_ENTRY_COUNT - 1,
                          TABLE_FRAME, KERN_OK, 1);

    verify_pdpt_call(INSTALL, pdpt_address, ARCH_PDPT_ENTRY_COUNT - 1, directory_address, KERN_OK, 1);
    verify_pml4_call(INSTALL, pml4_address, 0, pdpt_address, KERN_OK, 1);
    verify_pml4_call(INSTALL, pml4_address, ARCH_PML4_ENTRY_COUNT - 1, pdpt_address, KERN_OK, 1);
    verify_pml4_call(CLEAR, pml4_address, 0, pdpt_address, KERN_OK, 1);
    verify_pml4_call(CLEAR, pml4_address, 0, pdpt_address, KERN_EINVAL, 1);
    verify_pml4_call(CLEAR, pml4_address, ARCH_PML4_ENTRY_COUNT - 1, highest, KERN_EINVAL, 1);
    verify_pml4_call(CLEAR, pml4_address, ARCH_PML4_ENTRY_COUNT - 1, pdpt_address, KERN_OK, 1);
    verify_pml4_call(INSTALL, pml4_address, ARCH_PML4_ENTRY_COUNT, pdpt_address, KERN_EINVAL, 0);
    verify_pml4_call(CLEAR, pml4_address, ARCH_PML4_ENTRY_COUNT, pdpt_address, KERN_EINVAL, 0);
    const phys_addr_t invalid[] = {0, PDPT_FRAME + 1, WIDTH_LIMIT};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        verify_pml4_call(INSTALL, invalid[i], 2, pdpt_address, KERN_EINVAL, 0);
        verify_pml4_call(CLEAR, invalid[i], 2, pdpt_address, KERN_EINVAL, 0);
        verify_pml4_call(INSTALL, pml4_address, 2, invalid[i], KERN_EINVAL, 0);
        verify_pml4_call(CLEAR, pml4_address, 2, invalid[i], KERN_EINVAL, 0);
    }
    verify_pml4_call(INSTALL, pml4_address, 2, pml4_address, KERN_EINVAL, 0);
    verify_pml4_call(CLEAR, pml4_address, 2, pml4_address, KERN_EINVAL, 0);
    pml4[2] = 1;
    verify_pml4_call(INSTALL, pml4_address, 2, pdpt_address, KERN_EINVAL, 1);
    verify_pml4_call(CLEAR, pml4_address, 2, pdpt_address, KERN_EINVAL, 1);
    pml4[2] = 2;
    verify_pml4_call(INSTALL, pml4_address, 2, pdpt_address, KERN_EINVAL, 1);
    verify_pml4_call(CLEAR, pml4_address, 2, pdpt_address, KERN_EINVAL, 1);

    /* Correct child address alone is insufficient: compare every flag bit. */
    pml4[2] = pdpt_address | UINT64_C(1);
    verify_pml4_call(CLEAR, pml4_address, 2, pdpt_address, KERN_EINVAL, 1);
    pml4[2] = pdpt_address | UINT64_C(7);
    verify_pml4_call(CLEAR, pml4_address, 2, pdpt_address, KERN_EINVAL, 1);

    /* Rebind the fixture to exercise each role at the physical-width limit. */
    pdpt_address = highest;
    verify_pml4_call(INSTALL, pml4_address, 1, highest, KERN_OK, 1);
    verify_pml4_call(CLEAR, pml4_address, 1, highest, KERN_OK, 1);
    pdpt_address = PDPT_FRAME;
    pml4_address = highest;
    __builtin_memset(pml4, 0, sizeof(pml4));
    verify_pml4_call(INSTALL, highest, 0, pdpt_address, KERN_OK, 1);
    verify_pml4_call(CLEAR, highest, 0, pdpt_address, KERN_OK, 1);
}

int main(void)
{
    __builtin_memset(data, 0xa5, sizeof(data));
    verify_leaf();
    verify_permissions();
    verify_directory();
    verify_pdpt();
    verify_pml4();
    return 0;
}
