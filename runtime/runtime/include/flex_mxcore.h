#ifndef FLEX_MXCORE_H
#define FLEX_MXCORE_H

#include <stdint.h>
#include "flex_cluster_arch.h"

/* Register indices for 32-bit MMIO accesses. */
enum {
    MXCORE_TRIGGER     = 0x00 / 4,
    MXCORE_ACQUIRE     = 0x04 / 4,
    MXCORE_CONFIG_BASE = 0x20 / 4,
    MXCORE_CONFIG_REGS = 16,

    MXCORE_ITC_MASK_CLEAR   = 0x08 / 4,
    MXCORE_ITC_STATUS       = 0x0c / 4,
    MXCORE_ITC_STATUS_CLEAR = 0x14 / 4,

    MXCORE_DONE_EVENT = 1u << 0
};

static inline volatile uint32_t *flex_mxcore_regs(void)
{
    return (volatile uint32_t *)(uintptr_t)ARCH_MXCORE_REG_BASE;
}

static inline volatile uint32_t *flex_mxcore_itc(void)
{
    return (volatile uint32_t *)(uintptr_t)ARCH_ITC_REG_BASE;
}

/* Return the job ID on success or a negative value on failure. */
static inline int32_t flex_mxcore_acquire(void)
{
    return (int32_t)flex_mxcore_regs()[MXCORE_ACQUIRE];
}

/* Write the current configuration context. */
static inline void flex_mxcore_config(
    const uint32_t cfg[MXCORE_CONFIG_REGS])
{
    volatile uint32_t *mx = flex_mxcore_regs();

    for (unsigned i = 0; i < MXCORE_CONFIG_REGS; i++)
        mx[MXCORE_CONFIG_BASE + i] = cfg[i];
}

/* Submit one job and enable its completion event. */
static inline void flex_mxcore_trigger(void)
{
    volatile uint32_t *mx = flex_mxcore_regs();
    volatile uint32_t *itc = flex_mxcore_itc();

    /* Poll the completion event without interrupting the CPU. */
    itc[MXCORE_ITC_MASK_CLEAR] = MXCORE_DONE_EVENT;
    itc[MXCORE_ITC_STATUS_CLEAR] = MXCORE_DONE_EVENT;

    asm volatile("fence iorw, iorw" ::: "memory");

    mx[MXCORE_TRIGGER] = 0;

    asm volatile("fence iorw, iorw" ::: "memory");
}

/* Return 0 on completion or -1 on timeout. */
static inline int flex_mxcore_wait(uint32_t timeout)
{
    volatile uint32_t *itc = flex_mxcore_itc();

    while (timeout > 0) {
        if (itc[MXCORE_ITC_STATUS] & MXCORE_DONE_EVENT) {
            itc[MXCORE_ITC_STATUS_CLEAR] = MXCORE_DONE_EVENT;

            asm volatile("fence iorw, iorw" ::: "memory");

            return 0;
        }

        timeout--;
    }

    return -1;
}

#endif