/* SPDX-FileCopyrightText: 2026 Yusuf Sevim */
/* SPDX-License-Identifier: Apache-2.0 */

#include "heap_diag.h"

#include <errno.h>
#include <string.h>

#include <pbl/kernel/malloc.h>
#include <pbl/kernel/work.h>
#include <pbl/logging/logging.h>
#include <pbl/util/size.h>

PBL_LOG_MODULE_DECLARE(analytics, CONFIG_ANALYTICS_LOG_LEVEL);

#define CHECK_PERIOD_MS 60000
#define STATUS_CHECKS   5
#define CALLERS_CHECKS  30
#define WALK_CHUNK      16
#define WALK_ATTEMPTS   4

static const uint32_t s_thresholds[] = {
  12 * 1024, 10 * 1024, 8 * 1024, 6 * 1024, 4 * 1024, 3 * 1024, 2 * 1024,
};

uint8_t heap_diag_level(uint32_t max_free) {
  uint8_t level = 0;

  for (size_t i = 0; i < ARRAY_LENGTH(s_thresholds); i++) {
    if (max_free < s_thresholds[i]) {
      level++;
    }
  }
  return level;
}

unsigned int heap_diag_check(struct heap_diag_state *state, uint32_t max_free) {
  const uint8_t level = heap_diag_level(max_free);
  unsigned int log = 0;

  state->checks++;
  if (!state->started) {
    state->started = true;
    log = HEAP_DIAG_LOG_STATUS | HEAP_DIAG_LOG_CALLERS;
  } else {
    if (level != state->level) {
      log |= HEAP_DIAG_LOG_STATUS;
    }
    if (level > state->level) {
      log |= HEAP_DIAG_LOG_CALLERS;
    }
    if ((state->checks % STATUS_CHECKS) == 0) {
      log |= HEAP_DIAG_LOG_STATUS;
    }
    if ((state->checks % CALLERS_CHECKS) == 0) {
      log |= HEAP_DIAG_LOG_STATUS | HEAP_DIAG_LOG_CALLERS;
    }
  }
  state->level = level;
  return log;
}

void heap_diag_table_reset(struct heap_diag_table *table) {
  memset(table, 0, sizeof(*table));
}

void heap_diag_table_add(struct heap_diag_table *table, const struct pbl_heap_walk_block *block) {
  table->blocks++;
  if (!block->allocated) {
    table->free += block->bytes;
    if (block->bytes > table->max_free) {
      table->max_free = block->bytes;
    }
    return;
  }

  table->used += block->bytes;
  for (size_t i = 0; i < table->count; i++) {
    if (table->callers[i].pc == block->pc) {
      table->callers[i].bytes += block->bytes;
      table->callers[i].blocks++;
      return;
    }
  }
  const struct heap_diag_caller caller = {
    .pc = block->pc,
    .bytes = block->bytes,
    .blocks = 1,
  };
  if (table->count < ARRAY_LENGTH(table->callers)) {
    table->callers[table->count++] = caller;
    return;
  }

  // Full: the smallest entry makes room for a larger block
  size_t smallest = 0;
  for (size_t i = 1; i < table->count; i++) {
    if (table->callers[i].bytes < table->callers[smallest].bytes) {
      smallest = i;
    }
  }
  if (table->callers[smallest].bytes < caller.bytes) {
    table->other_bytes += table->callers[smallest].bytes;
    table->other_blocks += table->callers[smallest].blocks;
    table->callers[smallest] = caller;
  } else {
    table->other_bytes += caller.bytes;
    table->other_blocks++;
  }
}

void heap_diag_table_top(struct heap_diag_table *table) {
  for (size_t i = 1; i < table->count; i++) {
    const struct heap_diag_caller caller = table->callers[i];
    size_t j = i;

    while ((j > 0) && (table->callers[j - 1].bytes < caller.bytes)) {
      table->callers[j] = table->callers[j - 1];
      j--;
    }
    table->callers[j] = caller;
  }
  for (size_t i = HEAP_DIAG_TOP_CALLERS; i < table->count; i++) {
    table->other_bytes += table->callers[i].bytes;
    table->other_blocks += table->callers[i].blocks;
  }
  if (table->count > HEAP_DIAG_TOP_CALLERS) {
    table->count = HEAP_DIAG_TOP_CALLERS;
  }
}

int heap_diag_collect(struct pbl_heap *heap, struct heap_diag_table *table) {
  struct pbl_heap_walk_block chunk[WALK_CHUNK];

  for (int attempt = 0; attempt < WALK_ATTEMPTS; attempt++) {
    struct pbl_heap_walk walk;
    int count;

    heap_diag_table_reset(table);
    pbl_heap_walk_start(heap, &walk);
    while ((count = pbl_heap_walk_next(heap, &walk, chunk, ARRAY_LENGTH(chunk))) > 0) {
      for (int i = 0; i < count; i++) {
        heap_diag_table_add(table, &chunk[i]);
      }
    }
    if (count == 0) {
      return 0;
    }
  }
  return -EAGAIN;
}

static void prv_log_callers(struct heap_diag_table *table) {
  struct heap_diag_caller top[HEAP_DIAG_TOP_CALLERS] = {};

  heap_diag_table_top(table);
  memcpy(top, table->callers, table->count * sizeof(top[0]));
  PBL_LOG_INFO("Heap callers: max_free %u other %u B %u blocks", (unsigned int)table->max_free,
               (unsigned int)table->other_bytes, (unsigned int)table->other_blocks);
  for (size_t i = 0; i < HEAP_DIAG_TOP_CALLERS; i += 2) {
    PBL_LOG_INFO("Heap caller: 0x%x %u B %u, 0x%x %u B %u", (unsigned int)top[i].pc,
                 (unsigned int)top[i].bytes, (unsigned int)top[i].blocks,
                 (unsigned int)top[i + 1].pc, (unsigned int)top[i + 1].bytes,
                 (unsigned int)top[i + 1].blocks);
  }
}

static void prv_check(struct pbl_work *work);

static PBL_DELAYED_WORK_DEFINE(s_check_work, prv_check);
static struct heap_diag_state s_state;

static void prv_check(struct pbl_work *work) {
  struct heap_diag_table table;

  pbl_delayed_work_schedule_next(&s_check_work, pbl_ms_to_ticks(CHECK_PERIOD_MS));
  if (heap_diag_collect(pbl_malloc_heap(), &table) != 0) {
    PBL_LOG_DBG("Kernel heap: changing, check skipped");
    return;
  }

  const unsigned int log = heap_diag_check(&s_state, table.max_free);
  if (log & HEAP_DIAG_LOG_STATUS) {
    PBL_LOG_INFO("Kernel heap: used %u free %u max_free %u blocks %u", (unsigned int)table.used,
                 (unsigned int)table.free, (unsigned int)table.max_free,
                 (unsigned int)table.blocks);
  }
  if (log & HEAP_DIAG_LOG_CALLERS) {
    prv_log_callers(&table);
  }
}

void heap_diag_init(void) {
  pbl_delayed_work_reschedule(&pbl_sys_workq, &s_check_work, PBL_MSEC(CHECK_PERIOD_MS));
}
