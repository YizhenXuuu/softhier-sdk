# SPDX-License-Identifier: Apache-2.0
"""Export PyGolden inputs for HBM staging and expected MXCore V2 output bytes."""

import argparse
from pathlib import Path

from arch_mxcore_v2 import FlexClusterArch
from PyGolden.tests import gemm_mxcore_vector_gen


# PyGolden name, SRC_FMT register value, bits per element.
INPUTS = {
    "fp8": ("FP8", 3, 8),
    "e4m3": ("FP8ALT", 5, 8),
    "fp4": ("FP4", 8, 4),
}
# PyGolden result key, CTRL_ENGINE output selection, bits per element.
OUTPUTS = {
    "fp32": ("result", 0, 32),
    "bf16": ("result_bf16", 1 << 24, 16),
    "fp8": ("result_mx", 1 << 23, 8),
    "e4m3": ("result_mxfp8alt", 1 << 22, 8),
    "fp4": ("result_mxfp4", 1 << 21, 4),
}
BLOCK_BYTES = 32
OUTPUT_BLOCK_ELEMENTS = 32


def read_image(path, expected):
    words = Path(path).read_text().split()
    if len(words) != (expected + 3) // 4 or any(len(word) != 8 for word in words):
        raise ValueError(f"{path}: expected {expected} bytes packed as 32-bit words")
    return b"".join(int(word, 16).to_bytes(4, "little") for word in words)[:expected]


def write_array(header, name, data):
    header.write(f"static const uint8_t {name}[] = {{\n")
    for start in range(0, len(data), 16):
        header.write("    " + ", ".join(f"0x{b:02x}" for b in data[start:start + 16]) + ",\n")
    header.write("};\n\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ("seed", "m", "k", "n", "vs", "npe", "reuse", "bw"):
        parser.add_argument("--" + field, type=int, required=True)
    parser.add_argument("--input", choices=INPUTS, required=True)
    parser.add_argument("--output", choices=OUTPUTS, required=True)
    parser.add_argument("--out-dir", type=Path, required=True)
    args = parser.parse_args()
    arch = FlexClusterArch()
    m, k, n = args.m, args.k, args.n
    vs, npe, reuse = args.vs, args.npe, args.reuse
    for name, value in (("vs", vs), ("npe", npe), ("reuse", reuse)):
        if not 1 <= value <= 1024 or value & (value - 1):
            parser.error(f"{name} must be a power of two from 1 to 1024")
    bank_bits = arch.cluster_tcdm_bank_width
    max_bw = min(4096, bank_bits * arch.cluster_tcdm_bank_nb)
    if not 32 <= args.bw <= max_bw or args.bw & (args.bw - 1) or args.bw % bank_bits:
        parser.error(f"bw must be a power of two from 32 to {max_bw} bits spanning whole banks")
    dtype, src_fmt, input_bits = INPUTS[args.input]
    result_key, output_ctrl, output_bits = OUTPUTS[args.output]
    lanes = vs * 8 // input_bits
    if not (0 < m <= 1024 and 0 < n <= 1024 and 0 < k <= 4095):
        parser.error("M and N must be in [1, 1024] and K in [1, 4095]")
    if m % reuse or n % npe or k % lanes:
        parser.error(f"Use multiples of M={reuse}, N={npe}, K={lanes} for {args.input} input")

    # One input scale per 32 bytes. FP4 packs two elements in each byte.
    row_bytes = k * input_bits // 8
    blocks = (row_bytes + BLOCK_BYTES - 1) // BLOCK_BYTES
    vectors_per_block = min(BLOCK_BYTES // vs, k // lanes)
    a, b = m * row_bytes, n * row_bytes
    sa, sb = m * blocks, n * blocks
    z = (m * n * output_bits + 7) // 8
    groups = (npe + OUTPUT_BLOCK_ELEMENTS - 1) // OUTPUT_BLOCK_ELEMENTS
    sz = m * (n // npe) * groups if output_bits <= 8 else 0
    beat = args.bw // 8
    padding = -sb % beat
    if a + b + sa + sb + padding + z + sz >= arch.instruction_mem_size:
        parser.error("Embedded vectors exceed instruction memory. Use a smaller GEMM.")

    paths = gemm_mxcore_vector_gen(
        folder_path=args.out_dir, data_type=dtype, seed=args.seed, fp9_scale_range=[-4, 4],
        mdim=m, kdim=k, ndim=n, mxdotp_vector_size=vs, num_mx_units=npe,
        num_out_buffers=reuse, block_size=BLOCK_BYTES,
    )
    if paths["errors"]:
        raise SystemExit("PyGolden failed to generate the GEMM")
    inputs = read_image(paths["memory"], a + b + sa + sb)
    golden = read_image(paths[result_key], z + sz)

    # The V2 ELF loader writes instruction memory only. iDMA initializes HBM.
    limit = arch.instruction_mem_base + arch.instruction_mem_size
    (args.out_dir / "limits.ld").write_text(
        f'ASSERT(_edram <= {limit:#x}, "Code and vectors exceed V2 instruction memory")\n'
        'ASSERT(SIZEOF(.data) == 0 && SIZEOF(.hbm) == 0, "Use iDMA to initialize HBM")\n'
    )
    with (args.out_dir / "vectors.h").open("w") as header:
        header.write("#pragma once\n#include <stdint.h>\n\n")
        header.write(f"enum {{ M = {m}, K = {k}, N = {n}, INPUT_BITS = {input_bits}, "
                     f"BLOCKS = {blocks}, VECTORS_PER_BLOCK = {vectors_per_block}, "
                     f"OUTPUT_GROUPS = {groups} }};\n")
        header.write(f"#define OUTPUT_BITS {output_bits}\n")
        header.write(f"#define INPUT_FORMAT {src_fmt}u\n#define OUTPUT_CONTROL {output_ctrl:#x}u\n\n")
        write_array(header, "input_a", inputs[:a])
        write_array(header, "input_b", inputs[a:a + b])
        write_array(header, "input_sa", inputs[a + b:a + b + sa])
        write_array(header, "input_sb", inputs[a + b + sa:] + bytes(padding))
        write_array(header, "golden_z", golden[:z])
        if sz:
            write_array(header, "golden_sz", golden[z:])


if __name__ == "__main__":
    main()
