/* SPDX-FileCopyrightText: 2026 Yusuf Sevim */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <pbl/kernel/heap.h>

#define HEAP_DIAG_TOP_CALLERS 8
#define HEAP_DIAG_TABLE_SIZE  32

//! What a check logs.
enum {
  HEAP_DIAG_LOG_STATUS = 1 << 0,
  HEAP_DIAG_LOG_CALLERS = 1 << 1,
};

struct heap_diag_state {
  uint32_t checks;
  uint8_t level;
  bool started;
};

struct heap_diag_caller {
  uintptr_t pc;
  uint32_t bytes;
  uint32_t blocks;
};

struct heap_diag_table {
  struct heap_diag_caller callers[HEAP_DIAG_TABLE_SIZE];
  size_t count;
  uint32_t other_bytes;
  uint32_t other_blocks;
  uint32_t used;
  uint32_t free;
  uint32_t max_free;
  uint32_t blocks;
};

//! Number of thresholds (12, 10, 8, 6, 4, 3, 2 KiB) above @p max_free.
uint8_t heap_diag_level(uint32_t max_free);

//! One check a minute: what to log for a largest free block of @p max_free.
unsigned int heap_diag_check(struct heap_diag_state *state, uint32_t max_free);

void heap_diag_table_reset(struct heap_diag_table *table);

//! Adds a block; when the table is full, the smaller of it and the smallest entry goes to other.
void heap_diag_table_add(struct heap_diag_table *table, const struct pbl_heap_walk_block *block);

//! Keeps the HEAP_DIAG_TOP_CALLERS largest callers by bytes, largest first; the rest go to other.
void heap_diag_table_top(struct heap_diag_table *table);

//! Fills @p table from a walk of @p heap. Returns 0, or -EAGAIN if the heap kept changing.
int heap_diag_collect(struct pbl_heap *heap, struct heap_diag_table *table);

void heap_diag_init(void);
