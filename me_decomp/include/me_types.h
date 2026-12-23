#ifndef ME_TYPES_H
#define ME_TYPES_H

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef signed char        s8;
typedef signed short       s16;
typedef signed int         s32;
typedef signed long long   s64;
typedef unsigned int       usize;

#ifndef NULL
#ifdef __cplusplus
#define NULL 0
#else
#define NULL ((void *)0)
#endif
#endif

#define MMIO8(addr)  (*(volatile u8  *)(u32)(addr))
#define MMIO16(addr) (*(volatile u16 *)(u32)(addr))
#define MMIO32(addr) (*(volatile u32 *)(u32)(addr))

/*
 * Allegrex ME AVC coprocessor-style register instructions:
 *   avc_rd reg, rt  -> 0x68e00000 | (rt << 16) | (reg & 0xffff)
 *   avc_wr reg, rt  -> 0xb0e00000 | (rt << 16) | (reg & 0xffff)
 *
 * Note: binutils-2.16.1 doesn't know avc_rd/avc_wr mnemonics, so we emit them
 * via .word with a small helper macro or inline asm.
 */
#define AVC_RD_REG(reg, dst) do { \
    u32 _v; \
    __asm__ volatile( \
        ".set push\n\t.set noat\n\t" \
        ".word 0x68e00000 | ((%0) << 16) | %1\n\t" \
        ".set pop" \
        : "=r"(_v) : "i"((reg) & 0xffff) : "memory"); \
    (dst) = _v; \
} while (0)

static inline u32 me_sync(void) {
    __asm__ volatile("sync" ::: "memory");
    return 0;
}

static inline void me_dcache_hit_wb_inv(const void *addr) {
    __asm__ volatile("cache 0x1b, 0(%0)" :: "r"(addr) : "memory");
}

static inline void me_dcache_hit_inv(const void *addr) {
    __asm__ volatile("cache 0x19, 0(%0)" :: "r"(addr) : "memory");
}

static inline void me_icache_hit_inv(const void *addr) {
    __asm__ volatile("cache 0x08, 0(%0)" :: "r"(addr) : "memory");
}

#endif /* ME_TYPES_H */
