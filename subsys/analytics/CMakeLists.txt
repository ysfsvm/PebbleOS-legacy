# SPDX-FileCopyrightText: 2026 Core Devices LLC
# SPDX-License-Identifier: Apache-2.0

pbl_library()
pbl_library_sources(analytics.c native.c)
pbl_library_sources_ifdef(CONFIG_LEGACY_HEAP_DIAG heap_diag.c)
pbl_linker_sources(rom-start analytics.ld)
