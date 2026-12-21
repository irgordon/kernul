/*
 * tests/test_boot.c
 *
 * Deterministic tests for boot_info_validate(). Phase 0.
 *
 * Tests run in a hosted environment. No hardware required.
 * Each test function returns 0 on pass, 1 on failure.
 */

#include <kernul/boot.h>
#include <kernul/errors.h>
#include <kernul/mm.h>
#include <kernul/process.h>
#include <kernul/address_space.h>
#include <stdalign.h>
#include <kernul/types.h>

#ifdef KERNUL_TEST_PMM_HALT
#include <kernul/arch.h>
#include <setjmp.h>
#include <stdlib.h>
#endif

/* -------------------------------------------------------------------------
 * Minimal test harness
 * ---------------------------------------------------------------------- */

static int tests_run    = 0;
static int tests_failed = 0;

#define CHECK(label, expr) \
    do { \
        tests_run++; \
        if (!(expr)) { \
            tests_failed++; \
        } \
    } while (0)

/* -------------------------------------------------------------------------
 * boot_info_validate tests
 * ---------------------------------------------------------------------- */

static void test_valid_minimal(void)
{
    boot_info_t info = {0};

    info.regions[0].base = 0x100000;
    info.regions[0].end  = 0x200000;
    info.regions[0].type = PHYS_REGION_KERNEL;
    info.regions[1].base = 0x200000;
    info.regions[1].end  = 0x1000000;
    info.regions[1].type = PHYS_REGION_USABLE;
    info.num_regions       = 2;
    info.kernel_phys_start = 0x100000;
    info.kernel_phys_end   = 0x200000;

    CHECK("valid minimal boot_info passes",
          boot_info_validate(&info) == KERN_OK);
}

static void test_zero_regions(void)
{
    boot_info_t info = {0};
    info.num_regions = 0;

    CHECK("zero regions fails validation",
          boot_info_validate(&info) == KERN_EINVAL);
}

static void test_too_many_regions(void)
{
    boot_info_t info = {0};
    info.num_regions = BOOT_MAX_PHYS_REGIONS + 1;

    CHECK("num_regions exceeding max fails validation",
          boot_info_validate(&info) == KERN_EINVAL);
}

static void test_unaligned_base(void)
{
    boot_info_t info = {0};

    /* base is not page-aligned */
    info.regions[0].base = 0x100001;
    info.regions[0].end  = 0x200000;
    info.regions[0].type = PHYS_REGION_USABLE;
    info.num_regions     = 1;

    CHECK("unaligned region base fails validation",
          boot_info_validate(&info) == KERN_EINVAL);
}

static void test_unaligned_end(void)
{
    boot_info_t info = {0};

    info.regions[0].base = 0x100000;
    info.regions[0].end  = 0x200001;   /* not page-aligned */
    info.regions[0].type = PHYS_REGION_USABLE;
    info.num_regions     = 1;

    CHECK("unaligned region end fails validation",
          boot_info_validate(&info) == KERN_EINVAL);
}

static void test_inverted_range(void)
{
    boot_info_t info = {0};

    info.regions[0].base = 0x200000;
    info.regions[0].end  = 0x100000;   /* end < base */
    info.regions[0].type = PHYS_REGION_USABLE;
    info.num_regions     = 1;

    CHECK("inverted range (end < base) fails validation",
          boot_info_validate(&info) == KERN_EINVAL);
}

static void test_kernel_extent_no_kernel_region(void)
{
    boot_info_t info = {0};

    /* Kernel extent set but no matching PHYS_REGION_KERNEL entry */
    info.regions[0].base   = 0x100000;
    info.regions[0].end    = 0x1000000;
    info.regions[0].type   = PHYS_REGION_USABLE;
    info.num_regions         = 1;
    info.kernel_phys_start   = 0x100000;
    info.kernel_phys_end     = 0x200000;

    CHECK("kernel extent without KERNEL region entry fails validation",
          boot_info_validate(&info) == KERN_EINVAL);
}

static void test_map_ownership(void)
{
    const phys_addr_t page = MM_PAGE_SIZE;
    boot_info_t info = { .num_regions = BOOT_MAX_PHYS_REGIONS };

    CHECK("null handoff", boot_info_validate(NULL) == KERN_EINVAL);
    for (u32 i = 0; i < info.num_regions; ++i) {
        phys_addr_t base = (info.num_regions - i) * page;
        info.regions[i] = (phys_region_t){base, base + page, PHYS_REGION_USABLE};
    }
    CHECK("unordered adjacent ranges, full map, omitted extent",
          boot_info_validate(&info) == KERN_OK);

    info.num_regions = 3;
    info.regions[0] = (phys_region_t){page, 4 * page, PHYS_REGION_USABLE};
    info.regions[1] = (phys_region_t){8 * page, 9 * page, PHYS_REGION_UNUSABLE};
    info.regions[2] = (phys_region_t){3 * page, 5 * page, PHYS_REGION_RESERVED};
    CHECK("partial overlap across entries", boot_info_validate(&info) == KERN_EINVAL);
    info.regions[2].end = 4 * page;
    CHECK("contained reservation", boot_info_validate(&info) == KERN_EINVAL);

    info.num_regions = 1;
    info.regions[0].type = (phys_region_type_t)99;
    CHECK("unknown common type", boot_info_validate(&info) == KERN_EINVAL);
    info.regions[0].type = PHYS_REGION_RESERVED;
    info.kernel_phys_start = 2 * page;
    info.kernel_phys_end = 3 * page;
    CHECK("ordinary reservation cannot identify image", boot_info_validate(&info) == KERN_EINVAL);
    info.regions[0].type = PHYS_REGION_KERNEL;
    CHECK("kernel entry contains image", boot_info_validate(&info) == KERN_OK);
    info.kernel_phys_end = info.kernel_phys_start;
    CHECK("empty supplied image", boot_info_validate(&info) == KERN_EINVAL);
    info.kernel_phys_end = page;
    CHECK("reversed image", boot_info_validate(&info) == KERN_EINVAL);
    info.kernel_phys_start = page - 1;
    info.kernel_phys_end = 2 * page;
    CHECK("image starts outside kernel entry", boot_info_validate(&info) == KERN_EINVAL);
    info.kernel_phys_start = page;
    info.kernel_phys_end = 4 * page + 1;
    CHECK("image ends outside kernel entry", boot_info_validate(&info) == KERN_EINVAL);
    info.kernel_phys_start = info.kernel_phys_end = 0;
    info.regions[0].end = info.regions[0].base;
    CHECK("empty region", boot_info_validate(&info) == KERN_EINVAL);
}

/* Only synthetic page addresses are used, with at most three expected pages. */
static void verify_phys_window(phys_addr_t start, phys_addr_t end,
                               phys_addr_t reserved_start, phys_addr_t reserved_end,
                               phys_addr_t first, u64 pages)
{
    mm_phys_init(start, end, reserved_start, reserved_end);
    CHECK("initial available count", mm_phys_free_count() == pages);
    for (u64 i = 0; i < pages; ++i)
        CHECK("exact page address", mm_phys_alloc() == first + i * MM_PAGE_SIZE);
    CHECK("exhausted", mm_phys_alloc() == 0);
    CHECK("still exhausted", mm_phys_alloc() == 0);
    CHECK("exhausted count", mm_phys_free_count() == 0);
}

static void test_phys_windows(void)
{
    const phys_addr_t page = MM_PAGE_SIZE;
    const phys_addr_t top = mm_page_align_down(UINTPTR_MAX);

    verify_phys_window(4 * page, 7 * page, page, 2 * page, 4 * page, 3);
    verify_phys_window(4 * page, 7 * page, 8 * page, 9 * page, 4 * page, 3);
    verify_phys_window(4 * page, 7 * page, 7 * page, 8 * page, 4 * page, 3);
    verify_phys_window(4 * page, 7 * page, 3 * page, 4 * page, 4 * page, 3);
    verify_phys_window(0, 3 * page, 0, 0, page, 2);
    verify_phys_window(page + 1, 4 * page - 1, 0, 0, 2 * page, 1);
    verify_phys_window(page + 1, 2 * page - 1, 0, 0, 0, 0);
    verify_phys_window(page, 5 * page, 2 * page, 3 * page + 1, 4 * page, 1);
    verify_phys_window(page, 5 * page, 2 * page, UINTPTR_MAX, 0, 0);
    verify_phys_window(top - page, UINTPTR_MAX, 0, 0, top - page, 1);
    verify_phys_window(top + 1, UINTPTR_MAX, 0, 0, 0, 0);
}

#ifdef KERNUL_TEST_PMM_HALT
/* This hosted variant links the real PMM with this terminal double in place of arch/stub. */
static jmp_buf *expected_halt;

KERN_NORETURN void arch_halt(void)
{
    if (expected_halt == NULL)
        abort();
    longjmp(*expected_halt, 1);
}

static void verify_init_halts(phys_addr_t start, phys_addr_t end,
                              phys_addr_t reserved_start, phys_addr_t reserved_end)
{
    jmp_buf halt_target;

    mm_phys_init(MM_PAGE_SIZE, 3 * MM_PAGE_SIZE, 0, 0);
    expected_halt = &halt_target;
    if (setjmp(halt_target) == 0) {
        mm_phys_init(start, end, reserved_start, reserved_end);
        CHECK("malformed input returned", false);
    } else {
        CHECK("halt preserves count", mm_phys_free_count() == 2);
        CHECK("halt preserves cursor", mm_phys_alloc() == MM_PAGE_SIZE);
    }
    expected_halt = NULL;
}
#endif

/* -------------------------------------------------------------------------
 * tests/test_mm.c — PMM tests. Phase 2.
 * ---------------------------------------------------------------------- */

static void test_phys_alloc_basic(void)
{
    /*
     * Allocate a page and verify the address is non-zero and page-aligned.
     *
     * Note: mm_phys_init() must have been called before this test runs.
     * The test runner below calls it with a synthetic range.
     */
    phys_addr_t p = mm_phys_alloc();
    CHECK("mm_phys_alloc returns non-zero", p != 0);
    CHECK("mm_phys_alloc returns page-aligned address",
          mm_is_page_aligned(p));
}

static void test_phys_alloc_count_decreases(void)
{
    u64 before = mm_phys_free_count();
    phys_addr_t p = mm_phys_alloc();
    u64 after  = mm_phys_free_count();

    CHECK("allocation decreases free count by one",
          p != 0 && after == before - 1);

    mm_phys_free(p);
}

static void test_phys_alloc_sequential(void)
{
    phys_addr_t a = mm_phys_alloc();
    phys_addr_t b = mm_phys_alloc();

    CHECK("two allocations return different addresses",
          a != 0 && b != 0 && a != b);

    mm_phys_free(a);
    mm_phys_free(b);
}

/* -------------------------------------------------------------------------
 * assert.h tests. Phase 3.
 *
 * The passing path of ASSERT() is tested: if the process reaches the
 * check after the macro, the macro did not halt on a true condition.
 *
 * The failing path (assert_fail itself) is not testable in this harness
 * without a crash-recovery mechanism. It is verified by code review of
 * core/assert.c.
 * ---------------------------------------------------------------------- */

#include <kernul/assert.h>

static void test_assert_true_does_not_halt(void)
{
    ASSERT(1 == 1);
    CHECK("ASSERT on true condition does not halt", 1);
}

static void test_assert_nonzero_does_not_halt(void)
{
    int x = 42;
    ASSERT(x > 0);
    CHECK("ASSERT on non-zero expression does not halt", 1);
}

/* Hosted identity views borrow these aligned bytes. */
static _Alignas(MM_PAGE_SIZE) u8 backing[5 * MM_PAGE_SIZE];

KERN_STATIC_ASSERT(sizeof(struct process) <= MM_OBJECT_MAX_SIZE, "process capacity");
KERN_STATIC_ASSERT(sizeof(struct address_space) <= MM_OBJECT_MAX_SIZE, "address space capacity");
KERN_STATIC_ASSERT(alignof(struct process) <= alignof(max_align_t), "process alignment");
KERN_STATIC_ASSERT(alignof(struct address_space) <= alignof(max_align_t), "address space alignment");

static void test_objects(void)
{
    phys_addr_t base = (uptr)backing;
    mm_phys_init(base, base + 2 * MM_PAGE_SIZE, 0, 0);
    const u64 baseline = mm_phys_free_count();
    mm_object_free(NULL);
    CHECK("two frames", baseline == 2);
    CHECK("zero size", mm_object_alloc(0) == NULL);
    CHECK("oversize", mm_object_alloc(MM_OBJECT_MAX_SIZE + 1) == NULL);
    CHECK("invalid sizes preserve count", mm_phys_free_count() == baseline);
    u8 *full = mm_object_alloc(MM_OBJECT_MAX_SIZE);
    CHECK("full payload fits", full != NULL);
    if (full == NULL)
        return;
    volatile u8 *last = full + MM_OBJECT_MAX_SIZE - 1;
    *last = 99;
    CHECK("last byte writable", *last == 99);
    mm_object_free(full);
    CHECK("full payload reclaimed", mm_phys_free_count() == baseline);

    u8 *proc = mm_object_alloc(sizeof(struct process));
    u8 *space = mm_object_alloc(sizeof(struct address_space));
    CHECK("distinct live allocations", proc && space && proc != space);
    if (!proc || !space)
        return;
    CHECK("aligned payloads", (uptr)proc % alignof(max_align_t) == 0 &&
          (uptr)space % alignof(max_align_t) == 0);
    proc[0] = 11;
    space[0] = 22;
    CHECK("distinct live bytes", proc[0] == 11 && space[0] == 22);
    CHECK("exhaustion", mm_object_alloc(1) == NULL && mm_phys_free_count() == 0);
    mm_object_free(proc);
    u8 *reused = mm_object_alloc(sizeof(struct process));
    CHECK("same payload reused", reused == proc);
    if (!reused)
        return;
    reused[0] = 33;
    CHECK("survivor intact", space[0] == 22);
    mm_object_free(reused);
#ifdef KERNUL_TEST_PMM_HALT
    jmp_buf target;
    expected_halt = &target;
    if (setjmp(target) == 0) {
        mm_object_free(reused);
        CHECK("duplicate object release returned", false);
    }
    expected_halt = NULL;
    CHECK("duplicate release preserved state", mm_phys_free_count() == 1 && space[0] == 22);
#endif
    mm_object_free(space);
    CHECK("baseline restored", mm_phys_free_count() == baseline);
}

static void test_reuse(void)
{
    phys_addr_t base = (uptr)backing;
    mm_phys_init(base, base + 3 * MM_PAGE_SIZE, 0, 0);
    phys_addr_t a = mm_phys_alloc();
    phys_addr_t b = mm_phys_alloc();
    backing[MM_PAGE_SIZE] = 42;
    mm_phys_free(a);
    CHECK("returned before tail", mm_phys_alloc() == a);
    phys_addr_t c = mm_phys_alloc();
    backing[2 * MM_PAGE_SIZE] = 73;
    CHECK("all issued", mm_phys_alloc() == 0);
    mm_phys_free(b);
    mm_phys_free(a);
    CHECK("count after release", mm_phys_free_count() == 2);
    CHECK("LIFO first", mm_phys_alloc() == a);
    CHECK("LIFO second", mm_phys_alloc() == b);
    CHECK("live page survived", backing[2 * MM_PAGE_SIZE] == 73);
    mm_phys_free(c);
    mm_phys_free(b);
    mm_phys_free(a);
    CHECK("all returned", mm_phys_free_count() == 3);
    mm_phys_init(base, base + 3 * MM_PAGE_SIZE, 0, 0);
    CHECK("reset full count", mm_phys_free_count() == 3);
    CHECK("reset ascending", mm_phys_alloc() == base);
    CHECK("reset second", mm_phys_alloc() == base + MM_PAGE_SIZE);
}

#ifdef KERNUL_TEST_PMM_HALT
static void test_invalid_free(void)
{
    phys_addr_t base = (uptr)backing;
    phys_addr_t a = base + MM_PAGE_SIZE;
    phys_addr_t end = base + sizeof(backing);
    phys_addr_t invalid[] = {0, a + 1, base, a + 2 * MM_PAGE_SIZE, end, a};
    for (u32 i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        jmp_buf target;
        mm_phys_init(base, end, base, a);
        CHECK("first issued", mm_phys_alloc() == a);
        phys_addr_t b = mm_phys_alloc();
        *(u8 *)arch_phys_page_view(b) = 42;
        mm_phys_free(a);
        expected_halt = &target;
        if (setjmp(target) == 0) {
            mm_phys_free(invalid[i]);
            CHECK("invalid free returned", false);
        }
        expected_halt = NULL;
        CHECK("preserved count", mm_phys_free_count() == 3);
        CHECK("preserved live data", *(u8 *)arch_phys_page_view(b) == 42);
        CHECK("preserved next allocation", mm_phys_alloc() == a);
        mm_phys_free(a);
        mm_phys_free(b);
    }
}
#endif

int main(void)
{
    /* assert tests */
    test_assert_true_does_not_halt();
    test_assert_nonzero_does_not_halt();

    /* boot contract tests */
    test_valid_minimal();
    test_zero_regions();
    test_too_many_regions();
    test_unaligned_base();
    test_unaligned_end();
    test_inverted_range();
    test_kernel_extent_no_kernel_region();
    test_map_ownership();
    test_phys_windows();
#ifdef KERNUL_TEST_PMM_HALT
    verify_init_halts(1, 1, 0, 0);
    verify_init_halts(2, 1, 0, 0);
    verify_init_halts(1, MM_PAGE_SIZE, 2, 2);
    verify_init_halts(1, MM_PAGE_SIZE, 3, 2);
#endif

    /* PMM tests — initialize with synthetic range first */
    test_objects();
    test_reuse();
#ifdef KERNUL_TEST_PMM_HALT
    test_invalid_free();
#endif
    mm_phys_init((uptr)backing, (uptr)backing + sizeof(backing), 0, 0);

    test_phys_alloc_basic();
    test_phys_alloc_count_decreases();
    test_phys_alloc_sequential();

    if (tests_failed == 0) {
        return 0;
    } else {
        return 1;
    }
}
