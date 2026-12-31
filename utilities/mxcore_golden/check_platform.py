# SPDX-License-Identifier: Apache-2.0
"""Check the simulated MXCore geometry and west HBM endpoints against the SDK."""

import json
import re
import sys
from pathlib import Path


def check(case):
    header = (case / "flex_cluster_arch.h").read_text()
    fields = dict(re.findall(r"^#define ARCH_(\w+) (\w+)$", header, re.M))
    expected = tuple(int(fields["MXCORE_" + key], 0) for key in ("VS", "NPE", "REUSE", "TCDM_BW"))
    count = int(fields["NUM_CLUSTER_X"]) * int(fields["NUM_CLUSTER_Y"])
    system = json.loads((case / "gvsoc_platform.json").read_text())["system"]
    clusters = {name: tile["cluster"] for name, tile in system.items()
                if isinstance(tile, dict) and "cluster" in tile}
    if len(clusters) != count:
        raise SystemExit(f"Expected {count} clusters, found {len(clusters)}")

    for name, cluster in clusters.items():
        mx = cluster["mxcore"]
        bw = mx["tcdm_bank_width"] * mx["tcdm_bank_number"] * 8
        actual = (mx["vector_size"], mx["npe"], mx["reuse"], bw)
        if actual != expected:
            raise SystemExit(f"{name} MXCore (vs, npe, reuse, bw) = {actual}, SDK expects {expected}")
    if not json.loads((case / "gvsoc_config.json").read_text()).get("systemc"):
        raise SystemExit("GVSoC did not enable SystemC for the HBM platform")
    channels = int(fields["HBM_WEST_CHANNELS"], 0)
    west = {name for name in system if name.startswith("hbm_west_")}
    if not channels or west != {f"hbm_west_{i}" for i in range(channels)}:
        raise SystemExit(f"Expected {channels} west HBM channels, found {sorted(west)}")
    for name in west:
        if not system[name].get("dram", {}).get("require_systemc"):
            raise SystemExit(f"{name} has no SystemC DRAM endpoint")
    print(f"MXCORE_CONFIG_PASS clusters={count} hbm_west_channels={channels} "
          f"(vs, npe, reuse, bw)={expected}")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
