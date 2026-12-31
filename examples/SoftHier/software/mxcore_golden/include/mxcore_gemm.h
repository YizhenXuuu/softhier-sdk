// SPDX-License-Identifier: Apache-2.0

#ifndef MXCORE_GEMM_H
#define MXCORE_GEMM_H

#include "flex_dma_pattern.h"
#include "flex_mxcore.h"
#include "vectors.h"

enum {
    VS = ARCH_MXCORE_VS,
    NPE = ARCH_MXCORE_NPE,
    REUSE = ARCH_MXCORE_REUSE,
    CHUNKS = K * INPUT_BITS / (8 * VS),
    SDOTP = 19,
    ALIGN_BYTES = (ARCH_NOC_LINK_WIDTH > ARCH_MXCORE_TCDM_BW
                   ? ARCH_NOC_LINK_WIDTH : ARCH_MXCORE_TCDM_BW) / 8,
};

// Use the same layout in HBM and TCDM. DMA moves whole, aligned records,
// including padding. MXCore uses the individual array addresses in TCDM.
typedef struct {
    _Alignas(ALIGN_BYTES) uint8_t a[sizeof(input_a)];
    _Alignas(ALIGN_BYTES) uint8_t b[sizeof(input_b)];
    _Alignas(ALIGN_BYTES) uint8_t sa[sizeof(input_sa)];
    _Alignas(ALIGN_BYTES) uint8_t sb[sizeof(input_sb)];
} MxcoreInputs;

typedef struct {
    _Alignas(ALIGN_BYTES) uint8_t z[sizeof(golden_z)];
#if OUTPUT_BITS <= 8
    _Alignas(ALIGN_BYTES) uint8_t sz[sizeof(golden_sz)];
#endif
} MxcoreOutputs;

_Static_assert(ARCH_NUM_CORE_PER_CLUSTER == 1, "Core 0 must own both iDMA and MXCore");
_Static_assert(ARCH_HBM_WEST_CHANNELS > 0, "West HBM channel 0 is required");
_Static_assert(ALIGN_BYTES % ARCH_HBM_ACCESS_SIZE == 0, "DMA buffers must span full HBM accesses");
_Static_assert(sizeof(MxcoreInputs) + sizeof(MxcoreOutputs) <= ARCH_HBM_CHANNEL_SIZE,
               "GEMM buffers exceed one HBM channel");

static volatile MxcoreInputs inputs __attribute__((section(".l1")));
static volatile MxcoreOutputs outputs __attribute__((section(".l1")));

static inline void dma_copy(uint64_t dst, uint64_t src, size_t bytes)
{
    asm volatile("fence iorw, iorw" ::: "memory");
    flex_dma_async_1d(dst, src, bytes);
    flex_dma_async_wait_all();
    asm volatile("fence iorw, iorw" ::: "memory");
}

static int mxcore_gemm(uint64_t hbm_inputs, uint64_t hbm_outputs)
{
    dma_copy((uintptr_t)&inputs, hbm_inputs, sizeof(inputs));

    if (flex_mxcore_acquire() < 0) {
        printf("MXCORE_GOLDEN_FAIL acquire\n");
        return 1;
    }

    // Match the V2 testbench. INNER_TILES uses K/VS even for packed FP4,
    // while ITER_COUNT counts the actual dot products per row.
    static const uint32_t cfg[] = {
        (uintptr_t)inputs.a, (uintptr_t)inputs.b,
        (uintptr_t)inputs.sa, (uintptr_t)inputs.sb,
        0, (uintptr_t)outputs.z,
#if OUTPUT_BITS <= 8
        (uintptr_t)outputs.sz,
#else
        0,
#endif
        ((N & 1023u) << 22) | (K << 10) | (M & 1023u),
        OUTPUT_CONTROL | (INPUT_FORMAT << 9) | (SDOTP << 3),
        ((VECTORS_PER_BLOCK & 63u) << 23) | ((BLOCKS & 127u) << 16) |
            (((K / VS) & 127u) << 9) | (((N / NPE) & 31u) << 4) | ((M / REUSE) & 15u),
        REUSE * VS * INPUT_BITS, NPE * VS * INPUT_BITS,
        REUSE * NPE * 32, REUSE * NPE * OUTPUT_BITS,
        REUSE * OUTPUT_GROUPS * 8, REUSE * CHUNKS,
    };
    _Static_assert(sizeof(cfg) / sizeof(cfg[0]) == MXCORE_CONFIG_REGS, "Invalid config size");

    flex_mxcore_config(cfg);
    flex_mxcore_trigger();
    if (flex_mxcore_wait(1000000) != 0) {
        printf("MXCORE_GOLDEN_FAIL ITC event timeout\n");
        return 1;
    }

    dma_copy(hbm_outputs, (uintptr_t)&outputs, sizeof(outputs));
    return 0;
}

#endif
