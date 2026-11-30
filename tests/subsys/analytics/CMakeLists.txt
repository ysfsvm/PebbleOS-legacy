# SPDX-FileCopyrightText: 2026 Core Devices LLC
# SPDX-License-Identifier: Apache-2.0

pbl_clar_test(test_analytics_native
  SOURCES
    subsys/analytics/native.c
)

pbl_clar_test(test_analytics
  SOURCES
    subsys/analytics/analytics.c
  DEFINES
    PBL_NO_LINKER_SCRIPT=1
)

pbl_clar_test(test_analytics_heap_log
  SOURCES
    subsys/analytics/analytics.c
  DEFINES
    PBL_NO_LINKER_SCRIPT=1
    CONFIG_LEGACY_HEAP_HEARTBEAT_LOG
    CONFIG_ANALYTICS_LOG_LEVEL=100
)

pbl_clar_test(test_heap_diag
  SOURCES
    subsys/analytics/heap_diag.c
    kernel/heap.c
  DEFINES
    CONFIG_LEGACY_HEAP_DIAG
    CONFIG_MALLOC_INSTRUMENTATION
    CONFIG_ANALYTICS_LOG_LEVEL=100
)
