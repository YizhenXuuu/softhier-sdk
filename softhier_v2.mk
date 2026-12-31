# SPDX-License-Identifier: Apache-2.0
# From GVSoC: make -f soft_hier_sdk/softhier_v2.mk sh-v2-run [vs=... npe=... reuse=... bw=...]
SH_V2_SDK := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
SH_V2_ROOT := $(abspath $(SH_V2_SDK)/..)
SH_V2_APP := $(SH_V2_SDK)/examples/SoftHier/software/mxcore_golden
SH_V2_CONFIG := $(SH_V2_SDK)/examples/SoftHier/config
SH_V2_ARCH := $(SH_V2_CONFIG)/arch_mxcore_v2.py
SH_V2_TOOLS := $(SH_V2_SDK)/utilities/mxcore_golden
SH_V2_MXCORE := $(SH_V2_ROOT)/pulp/pulp/mxcore

# Keep the SystemC platform separate from older builds without HBM.
MX_WORK ?= $(SH_V2_ROOT)/build/mxcore-sdk-v2
SH_V2_WORK := $(abspath $(MX_WORK))/hbm
SH_V2_INSTALL := $(SH_V2_WORK)/install
SYSTEMC_HOME ?= $(SH_V2_ROOT)/third_party/systemc_install
DRAMSYS_PATH ?= $(SH_V2_ROOT)/build/sparse_dma/dram
DRAMSYS_SRC ?= $(SH_V2_ROOT)/build/dramsys-hbm2e/adapted/dramsys-rtl
SH_V2_DRAM_BUILD := $(SH_V2_WORK)/dramsys
DRAMSYS_LIB_DIR ?= $(SH_V2_DRAM_BUILD)/lib
DRAMSYS_SQLITE_SRC ?= $(DRAMSYS_SRC)/build/_deps/sqlite3-src
CMAKE ?= cmake
PYTHON ?= python3
RISCV_CC ?= riscv64-unknown-elf-gcc
RISCV_OBJDUMP ?= riscv64-unknown-elf-objdump

# Avoid running the config reader for unrelated targets in the root Makefile.
SH_V2_STANDALONE := $(filter softhier_v2.mk,$(notdir $(firstword $(MAKEFILE_LIST))))
ifneq ($(SH_V2_STANDALONE)$(filter sh-v2-%,$(MAKECMDGOALS)),)
SH_V2_DEFAULTS := $(shell cd $(SH_V2_CONFIG) && $(PYTHON) -B -c \
    'from arch_mxcore_v2 import FlexClusterArch; a = FlexClusterArch(); print(a.mxcore_vs, a.mxcore_npe, a.mxcore_reuse, a.mxcore_tcdm_bw, a.hbm_west_channels, a.hbm_type)')
ifneq ($(words $(SH_V2_DEFAULTS)),6)
$(error Cannot read $(SH_V2_ARCH))
endif
endif
vs ?= $(word 1,$(SH_V2_DEFAULTS))
npe ?= $(word 2,$(SH_V2_DEFAULTS))
reuse ?= $(word 3,$(SH_V2_DEFAULTS))
bw ?= $(word 4,$(SH_V2_DEFAULTS))
SH_V2_CHANNELS := $(word 5,$(SH_V2_DEFAULTS))
SH_V2_DRAM := $(word 6,$(SH_V2_DEFAULTS))
SH_V2_TARGET := pulp.chips.softhier_v2.topologies.softhier_2d_mesh_target:system/hbm_west_channels=$(SH_V2_CHANNELS),system/hbm_type=$(SH_V2_DRAM)
SH_V2_HW = mxcore_vs=$(vs) mxcore_npe=$(npe) mxcore_reuse=$(reuse) mxcore_tcdm_bw=$(bw)

seed ?= 42
input ?= fp8
output ?= fp8
m ?= 64
k ?= $(if $(filter fp4,$(input)),64,32)
n ?= 32
SH_V2_CASE := $(SH_V2_WORK)/pygolden/seed$(seed)/$(input)-$(output)-m$(m)-k$(k)-n$(n)-vs$(vs)-npe$(npe)-reuse$(reuse)-bw$(bw)

SH_V2_ENV = USE_GVRUN=1 USE_GVRUN2=1 GVRUN_TARGET_DIRS="$(SH_V2_ROOT)/pulp" \
    SYSTEMC_HOME="$(SYSTEMC_HOME)" PATH="$(SH_V2_INSTALL)/bin:$(SH_V2_ROOT)/gapy/bin:$(PATH)" \
    PYTHONPATH="$(SH_V2_INSTALL)/python:$(SH_V2_ROOT)/engine/python:$(SH_V2_ROOT)/pulp:$(SH_V2_ROOT)/pulp/models:$(SH_V2_ROOT)/core/models:$(SH_V2_ROOT)/gvrun/python:$(SH_V2_ROOT)/config_tree:$(SH_V2_ROOT)/gapy/python:$(PYTHONPATH)" \
    LD_LIBRARY_PATH="$(SH_V2_INSTALL)/lib:$(SYSTEMC_HOME)/lib64:$(DRAMSYS_LIB_DIR):$(LD_LIBRARY_PATH)"

.PHONY: sh-v2-hw sh-v2-dramsys sh-v2-config sh-v2-vectors sh-v2-sw sh-v2-hs sh-v2-run

# Build from the current checkout, leaving the SDK and model branches in place.
sh-v2-hw:
	@test -f "$(SYSTEMC_HOME)/include/systemc.h" && test -f "$(SYSTEMC_HOME)/lib64/libsystemc.so" \
	    || { echo "Set SYSTEMC_HOME to the SystemC installation used by DRAMSys. See the SDK README."; exit 1; }
	$(SH_V2_ENV) $(MAKE) -C "$(SH_V2_ROOT)" build TARGETS="$(SH_V2_TARGET)" \
	    BUILDDIR="$(SH_V2_WORK)/build" INSTALLDIR="$(SH_V2_INSTALL)"

# DRAMSys runs inside the GVSoC process. Reuse its host compilers and SystemC,
# but keep the adapted source tree and its previous build intact.
SH_V2_CACHE := $(SH_V2_WORK)/build/CMakeCache.txt
ifneq ($(wildcard $(SH_V2_CACHE)),)
SH_V2_HOST_COMPILERS = -DCMAKE_C_COMPILER="$(shell sed -n 's/^CMAKE_C_COMPILER:[^=]*=//p' "$(SH_V2_CACHE)")" \
    -DCMAKE_CXX_COMPILER="$(shell sed -n 's/^CMAKE_CXX_COMPILER:[^=]*=//p' "$(SH_V2_CACHE)")"
endif

sh-v2-dramsys:
	@test -f "$(DRAMSYS_SRC)/src/simulator/simulator/dramsys_lib.cpp" \
	    || { echo "Set DRAMSYS_SRC to the GVSoC-adapted DRAMSys source directory."; exit 1; }
	@test -f "$(SYSTEMC_HOME)/lib64/cmake/SystemCLanguage/SystemCLanguageConfig.cmake" \
	    || { echo "Check SYSTEMC_HOME=$(SYSTEMC_HOME) for the SystemC CMake package."; exit 1; }
	$(CMAKE) -S "$(DRAMSYS_SRC)" -B "$(SH_V2_DRAM_BUILD)" $(SH_V2_HOST_COMPILERS) \
	    -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_CXX_STANDARD=17 \
	    -Dsystemc_DIR="$(SYSTEMC_HOME)/lib64/cmake/SystemCLanguage" \
	    $(if $(wildcard $(DRAMSYS_SQLITE_SRC)/sqlite3.c),-DFETCHCONTENT_SOURCE_DIR_SQLITE3="$(DRAMSYS_SQLITE_SRC)") \
	    -DDRAMSYS_BUILD_CLI=ON -DDRAMSYS_BUILD_TESTS=OFF
	$(CMAKE) --build "$(SH_V2_DRAM_BUILD)" --target DRAMSys_Simulator --parallel 4

sh-v2-config:
	$(PYTHON) -B $(SH_V2_SDK)/utilities/config.py $(SH_V2_ARCH) \
	    --out-dir $(SH_V2_CASE) $(addprefix --param=,$(SH_V2_HW))

sh-v2-vectors: $(SH_V2_CASE)/vectors.h $(SH_V2_CASE)/limits.ld

# Both files come from the same PyGolden invocation.
$(SH_V2_WORK)/pygolden/%/vectors.h $(SH_V2_WORK)/pygolden/%/limits.ld: \
        $(SH_V2_TOOLS)/generate.py $(SH_V2_ARCH) $(SH_V2_SDK)/softhier_v2.mk \
        $(wildcard $(SH_V2_MXCORE)/PyGolden/*.py)
	mkdir -p $(SH_V2_CASE)
	PYTHONPATH="$(SH_V2_CONFIG):$(SH_V2_MXCORE):$(PYTHONPATH)" $(PYTHON) -B $(SH_V2_TOOLS)/generate.py \
	    --seed $(seed) --m $(m) --k $(k) --n $(n) --input $(input) --output $(output) \
	    --vs $(vs) --npe $(npe) --reuse $(reuse) --bw $(bw) --out-dir $(SH_V2_CASE)

sh-v2-sw: sh-v2-config sh-v2-vectors
	$(CMAKE) -S $(SH_V2_SDK)/runtime -B $(SH_V2_CASE) -DSRC_DIR=$(SH_V2_APP) \
	    -DCOMPILER=$(RISCV_CC) -DOBJDUMPER=$(RISCV_OBJDUMP) -DRISCV_ARCH=rv32imafdv_zfh
	$(CMAKE) --build $(SH_V2_CASE) --target dump >$(SH_V2_CASE)/compile.log 2>&1 \
	    || { tail -30 $(SH_V2_CASE)/compile.log; exit 1; }

sh-v2-hs: sh-v2-hw sh-v2-sw

# The V2 EOC register can exit with status 0 even when the application reports failure.
sh-v2-run: sh-v2-sw
	@test -f "$(SYSTEMC_HOME)/lib64/libsystemc.so" \
	    || { echo "Check SYSTEMC_HOME=$(SYSTEMC_HOME) for the SystemC runtime."; exit 1; }
	@test -x "$(SH_V2_INSTALL)/bin/gvsoc_launcher_sc" && test -f "$(SH_V2_INSTALL)/models/memory/dramsys_v2.so" \
	    || { echo "Build the HBM platform with sh-v2-hw first."; exit 1; }
	@test -f "$(DRAMSYS_PATH)/dramsys_configs/$(SH_V2_DRAM)" \
	    || { echo "Check DRAMSYS_PATH=$(DRAMSYS_PATH) for the HBM2E configuration."; exit 1; }
	@test -f "$(DRAMSYS_PATH)/libDRAMSys_Simulator.so" || test -f "$(DRAMSYS_LIB_DIR)/libDRAMSys_Simulator.so" \
	    || { echo "Run sh-v2-dramsys or set DRAMSYS_LIB_DIR to a compatible library directory."; exit 1; }
	@echo "MXCore seed=$(seed) m=$(m) k=$(k) n=$(n) input=$(input) output=$(output) $(SH_V2_HW)"
	cd $(SH_V2_CASE) && $(SH_V2_ENV) DRAMSYS_PATH="$(DRAMSYS_PATH)" \
	    GVSOC_HOME=$(SH_V2_INSTALL) GVSOC_MODELS=$(SH_V2_INSTALL)/models \
	    GVRUN_MODEL_PATH=$(SH_V2_INSTALL)/models timeout 300 $(SH_V2_INSTALL)/bin/gvrun \
	    --target="$(SH_V2_TARGET)" --work-dir=$(SH_V2_CASE) $(addprefix --parameter=system/,$(SH_V2_HW)) \
	    --parameter="system/binary=$(SH_V2_CASE)/softhier.elf" \
	    run >$(SH_V2_CASE)/run.log 2>&1 || { tail -30 $(SH_V2_CASE)/run.log; exit 1; }
	@tail -30 $(SH_V2_CASE)/run.log
	@$(PYTHON) -B $(SH_V2_TOOLS)/check_platform.py $(SH_V2_CASE)
	@grep -Fxq 'MXCORE_GOLDEN_PASS hbm_channel=0 itc_done=1 z_errors=0 scale_errors=0' $(SH_V2_CASE)/run.log \
	    || { echo "Missing MXCore HBM PASS line in $(SH_V2_CASE)/run.log"; exit 1; }
