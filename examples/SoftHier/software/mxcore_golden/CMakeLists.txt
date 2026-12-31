# SPDX-License-Identifier: Apache-2.0

set(SRC_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/main.c
)

set(SOURCES ${SRC_SOURCES} PARENT_SCOPE)
set(INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/include PARENT_SCOPE)

# Both the assembler and the C compiler must see this case's generated headers first.
set(APP_CFLAGS -I${CMAKE_BINARY_DIR} -DPRINTF_DISABLE_SUPPORT_LONG_LONG PARENT_SCOPE)
set(APP_LDFLAGS -nostdlib -T ${CMAKE_BINARY_DIR}/limits.ld -Wl,-Map=link.map PARENT_SCOPE)
set(APP_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/include/mxcore_gemm.h
    ${CMAKE_BINARY_DIR}/flex_cluster_arch.h
    ${CMAKE_BINARY_DIR}/flex_cluster_arch.inc
    ${CMAKE_BINARY_DIR}/vectors.h
    ${CMAKE_BINARY_DIR}/limits.ld
    PARENT_SCOPE
)
