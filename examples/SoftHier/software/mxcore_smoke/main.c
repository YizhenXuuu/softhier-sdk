#include "flex_printf.h"
#include "flex_runtime.h"
#include "flex_mxcore.h"

enum {
    M = 64,
    K = 32,
    N = 32
};

/* One tile for VS=32, NPE=32, Reuse=64, and a 64-byte TCDM beat. */
static volatile struct {
    uint8_t a[M * K], b[K * N];
    uint8_t scale_a[M], scale_b[64]; /* Pad B scales to a full beat. */
    uint8_t z[M * N], scale_z[M];
} tile __attribute__((section(".l1"), aligned(64)));

int main(void)
{
    if (flex_get_cluster_id() != 0 || !flex_is_first_core()) {
        for (;;) asm volatile("wfi");
    }

    for (unsigned i = 0; i < sizeof(tile.a); ++i) tile.a[i] = 0x3c; /* E5M2 1.0 */
    for (unsigned i = 0; i < sizeof(tile.b); ++i) tile.b[i] = 0x3c;
    for (unsigned i = 0; i < sizeof(tile.scale_a); ++i) tile.scale_a[i] = 0x7f;
    for (unsigned i = 0; i < sizeof(tile.scale_b); ++i) tile.scale_b[i] = 0x7f;
    for (unsigned i = 0; i < sizeof(tile.z); ++i) tile.z[i] = 0xa5;
    for (unsigned i = 0; i < sizeof(tile.scale_z); ++i) tile.scale_z[i] = 0xa5;

    if (flex_mxcore_acquire() < 0) {
        printf("MXCORE_SMOKE_FAIL acquire\n");
        flex_eoc(1);
        return 1;
    }

    static const uint32_t cfg[] = {
        (uintptr_t)tile.a, (uintptr_t)tile.b,
        (uintptr_t)tile.scale_a, (uintptr_t)tile.scale_b,
        0, (uintptr_t)tile.z, (uintptr_t)tile.scale_z,
        (N << 22) | (K << 10) | M,
        (1u << 23) | (3u << 9) | (19u << 3), /* E5M2 to E5M2, SDOTP */
        (1u << 23) | (1u << 16) | (1u << 9) | (1u << 4) | 1u,
        M * K * 8, N * K * 8, M * N * 32, M * N * 8, M * 8, M,
    };

    _Static_assert(sizeof(cfg) / sizeof(cfg[0]) ==
                MXCORE_CONFIG_REGS, "Invalid MXCore config size");

    flex_mxcore_config(cfg);
    flex_mxcore_trigger();

    if (flex_mxcore_wait(100000) != 0) {
        printf("MXCORE_SMOKE_FAIL ITC event timeout\n");
        flex_eoc(1);
        return 1;
    }

    unsigned z_errors = 0, scale_errors = 0;
    for (unsigned i = 0; i < sizeof(tile.z); ++i)
        z_errors += tile.z[i] != 0x78;

    for (unsigned i = 0; i < sizeof(tile.scale_z); ++i)
        scale_errors += tile.scale_z[i] != 0x75;

    const int failed = z_errors != 0 || scale_errors != 0;
    printf("MXCORE_SMOKE_%s itc_done=1 z_errors=%u scale_errors=%u\n",
           failed ? "FAIL" : "PASS", z_errors, scale_errors);
    flex_eoc(failed);
    return failed;
}
