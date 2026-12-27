/* Bootstrap and cache helpers by mcidclan, MIT; see the upstream LICENSE.
 * Keep this hardware layer separate from the bridge's ownership policy. */
#include <pspkernel.h>
#include <psputilsforkernel.h>
#include <psppower.h>
#include <me-core-mapper/me-core.h>
#include "custom_core_runtime.h"
#include "me_clock_rpc.h"
#include <string.h>

/* Exactly one cache line (40 bytes <= 64). SC and ME use uncached aliases. */
static struct __attribute__((aligned(64))) {
    volatile unsigned command, state, entry, job;
    volatile int result;
    volatile unsigned arg0, arg1, arg2, arg3;
    volatile unsigned rpc_count;
} control;
#define core ((volatile __typeof__(control) *)customCoreUncachedAddress((uintptr_t)&control))
#define core_sync() __asm__ volatile("sync" ::: "memory")

static unsigned saved_boot[128];
static unsigned saved_reset;

/* Entered by upstream meLibHandler with its FAT/T2 stack and memory setup.
 * Stays resident in kernel .text across playback sessions, servicing both
 * video worker jobs (CORE_JOB) and Sony scePowerSetClockFrequency() IPC RPCs
 * (cmd 7, 0x187, 0x186, 0x183/0x184, 8, 0x185) with zero EDRAM backup. */
void meLibOnProcess(void)
{
    meLibDcacheWritebackInvalidateAll();
    meLibIcacheInvalidateAll();
    me_hw_init_ipc_poll();
    core->state = CORE_READY;
    core_sync();
    for (;;) {
        if (me_hw_poll_sony_rpc()) {
            core->rpc_count = core->rpc_count + 1u;
            core_sync();
        }
        unsigned command = core->command;
        core_sync();
        if (command == CORE_JOB) {
            core->state = CORE_RUNNING;
            unsigned entry_addr = core->entry;
            int result = -1;
            if (entry_addr) {
                int (*worker)(int, void *) = (void *)(uintptr_t)entry_addr;
                void *job = (void *)(uintptr_t)core->job;
                result = worker(0, job);
            }
            core_sync();
            if (me_hw_poll_sony_rpc()) {
                core->rpc_count = core->rpc_count + 1u;
            }
            core->result = result;
            core->state = CORE_READY;
            core_sync();
            core->command = CORE_IDLE;
            core_sync();
        } else if (command == CORE_SYNC_CACHE) {
            core->state = CORE_RUNNING;
            meLibDcacheWritebackInvalidateAll();
            meLibIcacheInvalidateAll();
            core->result = 0;
            core->state = CORE_READY;
            core_sync();
            core->command = CORE_IDLE;
            core_sync();
        } else if (command == CORE_SET_CLOCK) {
            core->state = CORE_RUNNING;
            int ret = 0;
            uint32_t cnum = core->arg0, cden = core->arg1;
            uint32_t bnum = core->arg2, bden = core->arg3;
            if (cden > 0u) ret = me_hw_set_cpu_clock(cnum, cden);
            if (ret == 0 && bden > 0u) ret = me_hw_set_bus_clock(bnum, bden);
            core->result = ret;
            core->state = CORE_READY;
            core_sync();
            core->command = CORE_IDLE;
            core_sync();
        } else if (command == CORE_STOP) {
            meLibDcacheWritebackInvalidateAll();
            ME_REG(0xbc300008u) = 0u;
            ME_REG(0xbc300000u) = 0xffffffffu;
            core_sync();
            core->state = CORE_STOPPED;
            core_sync();
            /* The SC asserts reset before releasing this kernel bridge.
             * Remain halted even if an interrupt wakes HALT. */
            for (;;) __asm__ volatile(".word 0x70000000; nop" ::: "memory");
        } else {
            __asm__ volatile(
                "nop; nop; nop; nop; nop; nop; nop; nop;"
                "nop; nop; nop; nop; nop; nop; nop; nop;"
                "nop; nop; nop; nop; nop; nop; nop; nop;"
                "nop; nop; nop; nop; nop; nop; nop; nop;");
        }
    }
}

CustomCoreStatus customCoreStatus(void)
{
    CustomCoreStatus status = {core->command, core->state, core->result, core->rpc_count};
    core_sync();
    return status;
}
void customCoreSetEntry(uint32_t entry)
{
    core->entry = entry ? (entry | 0x80000000u) : 0u;
    core_sync();
}
void customCoreSyncCache(void)
{
    core->result = 0;
    core_sync();
    core->command = CORE_SYNC_CACHE;
    core_sync();
}
void customCoreSubmit(MeJob *job)
{
    core->job = (uintptr_t)job | 0x80000000u;
    core->result = 0;
    core_sync();
    core->command = CORE_JOB;
    core_sync();
}
void customCoreSetClock(uint32_t cpu_num, uint32_t cpu_den, uint32_t bus_num, uint32_t bus_den)
{
    core->arg0 = cpu_num;
    core->arg1 = cpu_den;
    core->arg2 = bus_num;
    core->arg3 = bus_den;
    core->result = 0;
    core_sync();
    core->command = CORE_SET_CLOCK;
    core_sync();
}
void customCoreStop(void)
{
    core->command = CORE_STOP;
    core_sync();
}
int customCoreStart(uint32_t entry, CustomCoreBoot *boot)
{
    unsigned size = &__stop__me_section - &__start__me_section;
    if (!entry || size > sizeof(saved_boot)) return -4;
    /* Defer hardware sleep/suspend while Custom Core owns ME.
     * scePowerSetClockFrequency() IS serviced live via me_hw_poll_sony_rpc(). */
    int ret = scePowerLock(0);
    if (ret < 0) return ret;
    saved_reset = HW_SYS_RESET_ENABLE;
    for (unsigned i = 0; i < sizeof(saved_boot) / sizeof(saved_boot[0]); ++i)
        saved_boot[i] = hw(ME_HANDLER_BASE + i * 4);
    *boot = (CustomCoreBoot){size, saved_reset, saved_boot[0x60 / 4],
                            saved_boot[0x64 / 4], saved_boot[0x68 / 4]};
    memset(&control, 0, sizeof(control));
    sceKernelDcacheWritebackInvalidateRange(&control, sizeof(control));
    core->entry = entry | 0x80000000u;
    core_sync();
    /* Upstream Custom Core bootstrap, called directly by the kernel bridge.
     * Stop the old core before replacing its SRAM instructions. */
    int intr = sceKernelCpuSuspendIntr();
    HW_SYS_RESET_ENABLE = saved_reset | 0x14;
    core_sync();
    memcpy((void *)ME_HANDLER_BASE, &__start__me_section, size);
    sceKernelDcacheWritebackInvalidateAll();
    sceKernelIcacheInvalidateAll();
    HW_SYS_RESET_ENABLE = saved_reset;
    core_sync();
    sceKernelCpuResumeIntrWithSync(intr);
    return 0;
}

void customCoreHoldReset(void)
{
    int intr = sceKernelCpuSuspendIntr();
    HW_SYS_RESET_ENABLE |= 0x14u;
    core_sync();
    sceKernelCpuResumeIntrWithSync(intr);
}

void customCoreReleaseReset(void)
{
    unsigned size = &__stop__me_section - &__start__me_section;
    if (size > sizeof(saved_boot)) return;
    memset(&control, 0, sizeof(control));
    sceKernelDcacheWritebackInvalidateRange(&control, sizeof(control));
    int intr = sceKernelCpuSuspendIntr();
    HW_SYS_RESET_ENABLE |= 0x14u;
    core_sync();
    memcpy((void *)ME_HANDLER_BASE, &__start__me_section, size);
    sceKernelDcacheWritebackInvalidateAll();
    sceKernelIcacheInvalidateAll();
    HW_SYS_RESET_ENABLE &= ~0x14u;
    core_sync();
    sceKernelCpuResumeIntrWithSync(intr);
}

void customCoreRestore(void)
{
    int intr = sceKernelCpuSuspendIntr();
    HW_SYS_RESET_ENABLE = saved_reset | 0x14;
    core_sync();
    for (unsigned i = 0; i < sizeof(saved_boot) / sizeof(saved_boot[0]); ++i)
        hw(ME_HANDLER_BASE + i * 4) = saved_boot[i];
    sceKernelDcacheWritebackInvalidateAll();
    sceKernelIcacheInvalidateAll();
    HW_SYS_RESET_ENABLE = saved_reset;
    core_sync();
    sceKernelCpuResumeIntrWithSync(intr);
    scePowerUnlock(0);
}
