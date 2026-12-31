// SPDX-License-Identifier: Apache-2.0

// Select the case's generated header before the runtime includes its defaults.
#include <flex_cluster_arch.h>
#include "flex_printf.h"
#include "flex_runtime.h"
#include "mxcore_gemm.h"

// Keep the initialization and verification buffers separate from the MXCore tile.
static volatile MxcoreInputs staging __attribute__((section(".l1")));
static volatile MxcoreOutputs readback __attribute__((section(".l1")));

static void prepare_buffers(uint64_t hbm_inputs)
{
    for (unsigned i = 0; i < sizeof(staging.a); ++i)
        staging.a[i] = input_a[i];
    for (unsigned i = 0; i < sizeof(staging.b); ++i)
        staging.b[i] = input_b[i];
    for (unsigned i = 0; i < sizeof(staging.sa); ++i)
        staging.sa[i] = input_sa[i];
    for (unsigned i = 0; i < sizeof(staging.sb); ++i)
        staging.sb[i] = input_sb[i];

    // A missing MXCore write or DMA readback must fail the comparison.
    for (unsigned i = 0; i < sizeof(outputs.z); ++i)
        outputs.z[i] = readback.z[i] = golden_z[i] ^ 0xffu;
#if OUTPUT_BITS <= 8
    for (unsigned i = 0; i < sizeof(outputs.sz); ++i)
        outputs.sz[i] = readback.sz[i] = golden_sz[i] ^ 0xffu;
#endif

    dma_copy(hbm_inputs, (uintptr_t)&staging, sizeof(staging));
}

static unsigned compare(const char *name, const volatile uint8_t *actual,
                        const uint8_t *expected, unsigned size)
{
    unsigned errors = 0;
    for (unsigned i = 0; i < size; ++i) {
        unsigned value = actual[i];
        if (value != expected[i]) {
            if (errors == 0)
                printf("%s byte %u expected 0x%02x got 0x%02x\n",
                       name, i, (unsigned)expected[i], value);
            ++errors;
        }
    }
    return errors;
}

static int check_outputs(uint64_t hbm_outputs)
{
    dma_copy((uintptr_t)&readback, hbm_outputs, sizeof(readback));

    unsigned z_errors = compare("Z", readback.z, golden_z, sizeof(readback.z));
    unsigned scale_errors = 0;
#if OUTPUT_BITS <= 8
    scale_errors = compare("SZ", readback.sz, golden_sz, sizeof(readback.sz));
#endif
    int failed = z_errors != 0 || scale_errors != 0;
    printf("MXCORE_GOLDEN_%s hbm_channel=0 itc_done=1 z_errors=%u scale_errors=%u\n",
           failed ? "FAIL" : "PASS", z_errors, scale_errors);
    return failed;
}

int main(void)
{
    if (flex_get_cluster_id() != 0 || !flex_is_first_core())
        return 0; // flex_start.s parks other cores in WFI.

    const uint64_t hbm_inputs = hbm_west(0, 0);
    const uint64_t hbm_outputs = hbm_inputs + sizeof(MxcoreInputs);

    prepare_buffers(hbm_inputs);
    int failed = mxcore_gemm(hbm_inputs, hbm_outputs);
    if (!failed)
        failed = check_outputs(hbm_outputs);

    flex_eoc(failed);
    return failed;
}
