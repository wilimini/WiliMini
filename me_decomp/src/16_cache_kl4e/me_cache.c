#include "me_types.h"

// @target 0x8838bc10 0x28 me_dcache_writeback_invalidate_all
void me_dcache_writeback_invalidate_all(void)
{
    u32 cfg;
    __asm__ volatile("mfc0 %0, $16" : "=r"(cfg));
    u32 size = 2048u << ((cfg >> 6) & 7u);
    do {
        size -= 64u;
        __asm__ volatile(
            "cache 0x14, 0(%0)\n\t"
            "cache 0x14, 0(%0)"
            :: "r"(size) : "memory");
    } while (size != 0);
    __asm__ volatile("sync" ::: "memory");
}

// @target 0x8838bc38 0x84 me_dcache_writeback_range
void me_dcache_writeback_range(void *addr, u32 size)
{
    u32 start = (u32)addr;
    u32 end = start + size;
    if ((size >> 17) == 0) {
        if (end != start) {
            u32 aligned_end = ((end + 63u) & ~63u) | (start & 63u);
            do {
                __asm__ volatile("cache 0x1b, 0(%0)" :: "r"(start) : "memory");
                start += 64u;
            } while (start != aligned_end);
        }
        __asm__ volatile("sync" ::: "memory");
        return;
    }

    u32 base = start & ~63u;
    u32 len = end - base;
    s32 off = -8192;
    do {
        u32 idx = (u32)off;
        u32 tag0, tag1;
        __asm__ volatile(
            "cache 0x10, 8192(%2)\n\t"
            "mfc0 %0, $28\n\t"
            "mfc0 %1, $29"
            : "=r"(tag0), "=r"(tag1) : "r"(off) : "memory");
        u32 a0 = (idx & 0x1fffu) | ((tag0 & 0x7ffffu) << 13);
        if ((a0 - base) < len) {
            __asm__ volatile("cache 0x1b, 0(%0)" :: "r"(a0) : "memory");
        }
        u32 a1 = (idx & 0x1fffu) | ((tag1 & 0x7ffffu) << 13);
        if ((a1 - base) < len) {
            __asm__ volatile("cache 0x1b, 0(%0)" :: "r"(a1) : "memory");
        }
        off += 64;
    } while (off != 0);
    __asm__ volatile("sync" ::: "memory");
}

// @target 0x8838bcbc 0x90 me_dcache_invalidate_range
int me_dcache_invalidate_range(void *addr, u32 size)
{
    if (size == 0) {
        return 0;
    }
    u32 start = (u32)addr;
    if (((start | size) & 63u) != 0) {
        return (int)0x8002044c;
    }
    if (size < 0xa000u) {
        u32 end = start + size;
        do {
            __asm__ volatile("cache 0x19, 0(%0)" :: "r"(start) : "memory");
            start += 64u;
        } while (start != end);
        return 0;
    }

    u32 idx = 8128u;
    for (;;) {
        u32 tag0, tag1;
        __asm__ volatile(
            "cache 0x10, 0(%2)\n\t"
            "mfc0 %0, $28\n\t"
            "mfc0 %1, $29"
            : "=r"(tag0), "=r"(tag1) : "r"(idx) : "memory");
        u32 a0 = (idx & 0x1fffu) | ((tag0 & 0x7ffffu) << 13);
        if ((a0 - start) < size) {
            tag0 = 0;
        }
        u32 a1 = (idx & 0x1fffu) | ((tag1 & 0x7ffffu) << 13);
        if ((a1 - start) < size) {
            tag1 = 0;
        }
        __asm__ volatile(
            "mtc0 %0, $28\n\t"
            "mtc0 %1, $29\n\t"
            "cache 0x11, 0(%2)"
            :: "r"(tag0), "r"(tag1), "r"(idx) : "memory");
        if (idx == 0) {
            break;
        }
        idx -= 64u;
    }
    return 0;
}

// @target 0x8838bd4c 0xa0 me_dcache_wb_only_range
void me_dcache_wb_only_range(void *addr, u32 size)
{
    u32 start = (u32)addr;
    u32 end = start + size;
    if ((size >> 16) == 0) {
        if (end != start) {
            u32 aligned_end = ((end + 63u) & ~63u) | (start & 63u);
            do {
                __asm__ volatile("cache 0x1a, 0(%0)" :: "r"(start) : "memory");
                start += 64u;
            } while (start != aligned_end);
        }
        __asm__ volatile("sync" ::: "memory");
        return;
    }

    u32 base = start & ~63u;
    u32 len = end - base;
    u32 saved_ic;
    __asm__ volatile("mfic %0, $0" : "=r"(saved_ic));
    s32 off = -8192;
    do {
        u32 idx = (u32)off;
        u32 tag0, tag1;
        __asm__ volatile(
            "mtic $0, $0\n\t"
            "cache 0x10, 8192(%2)\n\t"
            "mfc0 %0, $28\n\t"
            "mfc0 %1, $29\n\t"
            "mtic %3, $0"
            : "=r"(tag0), "=r"(tag1) : "r"(off), "r"(saved_ic) : "memory");
        u32 a0 = (idx & 0x1fffu) | ((tag0 & 0x7ffffu) << 13);
        if ((a0 - base) < len) {
            __asm__ volatile("cache 0x1a, 0(%0)" :: "r"(a0) : "memory");
        }
        u32 a1 = (idx & 0x1fffu) | ((tag1 & 0x7ffffu) << 13);
        if ((a1 - base) < len) {
            __asm__ volatile("cache 0x1a, 0(%0)" :: "r"(a1) : "memory");
        }
        off += 64;
    } while (off != 0);
    __asm__ volatile("sync" ::: "memory");
}

// @target 0x8838bdec 0x3c me_setjmp
int me_setjmp(u32 *env)
{
    __asm__ volatile(
        "sw $ra, 0(%0)\n\t"
        "sw $gp, 44(%0)\n\t"
        "sw $sp, 4(%0)\n\t"
        "sw $fp, 8(%0)\n\t"
        "sw $s0, 12(%0)\n\t"
        "sw $s1, 16(%0)\n\t"
        "sw $s2, 20(%0)\n\t"
        "sw $s3, 24(%0)\n\t"
        "sw $s4, 28(%0)\n\t"
        "sw $s5, 32(%0)\n\t"
        "sw $s6, 36(%0)\n\t"
        "sw $s7, 40(%0)"
        :: "r"(env) : "memory");
    return 0;
}

// @target 0x8838be28 0x3c me_longjmp
int me_longjmp(u32 *env, int val)
{
    __asm__ volatile(
        "lw $ra, 0(%0)\n\t"
        "lw $gp, 44(%0)\n\t"
        "lw $sp, 4(%0)\n\t"
        "lw $fp, 8(%0)\n\t"
        "lw $s0, 12(%0)\n\t"
        "lw $s1, 16(%0)\n\t"
        "lw $s2, 20(%0)\n\t"
        "lw $s3, 24(%0)\n\t"
        "lw $s4, 28(%0)\n\t"
        "lw $s5, 32(%0)\n\t"
        "lw $s6, 36(%0)\n\t"
        "lw $s7, 40(%0)"
        :: "r"(env) : "memory");
    return val;
}
