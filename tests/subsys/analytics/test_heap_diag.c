/* SPDX-FileCopyrightText: 2026 Yusuf Sevim */
/* SPDX-License-Identifier: Apache-2.0 */

#include <errno.h>
#include <stdint.h>
#include <string.h>

#include <pbl/kernel/heap.h>

#include <analytics/heap_diag.h>
#include <clar.h>

static uint32_t s_heap_space[2048];
static struct pbl_heap s_heap;
static struct heap_diag_state s_state;

void test_heap_diag__initialize(void) {
  memset(&s_state, 0, sizeof(s_state));
  pbl_heap_init(&s_heap, s_heap_space, s_heap_space + 2048, false);
}

static unsigned int prv_check(uint32_t max_free) {
  return heap_diag_check(&s_state, max_free);
}

void test_heap_diag__levels(void) {
  cl_assert_equal_i(heap_diag_level(20000), 0);
  cl_assert_equal_i(heap_diag_level(12 * 1024), 0);
  cl_assert_equal_i(heap_diag_level(12 * 1024 - 1), 1);
  cl_assert_equal_i(heap_diag_level(9000), 2);
  cl_assert_equal_i(heap_diag_level(5000), 4);
  cl_assert_equal_i(heap_diag_level(2992), 6);
  cl_assert_equal_i(heap_diag_level(100), 7);
}

void test_heap_diag__first_check_logs_everything(void) {
  cl_assert_equal_i(prv_check(20000), HEAP_DIAG_LOG_STATUS | HEAP_DIAG_LOG_CALLERS);
}

void test_heap_diag__status_every_fifth_check(void) {
  prv_check(20000);
  for (int i = 2; i <= 4; i++) {
    cl_assert_equal_i(prv_check(20000), 0);
  }
  cl_assert_equal_i(prv_check(20000), HEAP_DIAG_LOG_STATUS);
}

void test_heap_diag__callers_every_thirtieth_check(void) {
  unsigned int log = 0;

  prv_check(20000);
  for (int i = 2; i <= 29; i++) {
    cl_assert_equal_i(prv_check(20000) & HEAP_DIAG_LOG_CALLERS, 0);
  }
  log = prv_check(20000);
  cl_assert_equal_i(log, HEAP_DIAG_LOG_STATUS | HEAP_DIAG_LOG_CALLERS);
}

void test_heap_diag__downward_crossing_logs_callers(void) {
  prv_check(13000);
  cl_assert_equal_i(prv_check(11000), HEAP_DIAG_LOG_STATUS | HEAP_DIAG_LOG_CALLERS);
  cl_assert_equal_i(prv_check(10500), 0);
  cl_assert_equal_i(prv_check(2500), HEAP_DIAG_LOG_STATUS | HEAP_DIAG_LOG_CALLERS);
}

void test_heap_diag__upward_crossing_logs_status_only(void) {
  prv_check(5000);
  cl_assert_equal_i(prv_check(7000), HEAP_DIAG_LOG_STATUS);
  cl_assert_equal_i(prv_check(7100), 0);
}

void test_heap_diag__collect_counts_blocks_by_caller(void) {
  struct heap_diag_table table;
  void *small[10];

  for (int i = 0; i < 10; i++) {
    small[i] = pbl_heap_alloc(&s_heap, 28, 0x1000);
  }
  void *big = pbl_heap_alloc(&s_heap, 1000, 0x2000);
  void *other = pbl_heap_alloc(&s_heap, 100, 0x3000);
  pbl_heap_free(&s_heap, small[3], 0);

  cl_assert_equal_i(heap_diag_collect(&s_heap, &table), 0);
  heap_diag_table_top(&table);

  unsigned int used = 0, free_bytes = 0, max_free = 0;
  pbl_heap_stats(&s_heap, &used, &free_bytes, &max_free);
  cl_assert_equal_i(table.used, used);
  cl_assert_equal_i(table.free, free_bytes);
  cl_assert_equal_i(table.max_free, max_free);
  cl_assert_equal_i(table.count, 3);
  cl_assert_equal_i(table.callers[0].pc, 0x2000);
  cl_assert_equal_i(table.callers[0].blocks, 1);
  cl_assert_equal_i(table.callers[1].pc, 0x1000);
  cl_assert_equal_i(table.callers[1].blocks, 9);
  cl_assert_equal_i(table.callers[2].pc, 0x3000);
  cl_assert_equal_i(table.other_blocks, 0);
  (void)big;
  (void)other;
}

void test_heap_diag__top_keeps_eight_and_sums_the_rest(void) {
  struct heap_diag_table table;

  for (uintptr_t pc = 1; pc <= 12; pc++) {
    pbl_heap_alloc(&s_heap, pc * 40, pc);
  }
  cl_assert_equal_i(heap_diag_collect(&s_heap, &table), 0);
  heap_diag_table_top(&table);

  cl_assert_equal_i(table.count, HEAP_DIAG_TOP_CALLERS);
  for (size_t i = 0; i < HEAP_DIAG_TOP_CALLERS; i++) {
    cl_assert_equal_i(table.callers[i].pc, 12 - i);
  }
  cl_assert_equal_i(table.other_blocks, 4);
}

void test_heap_diag__callers_beyond_the_table_go_to_other(void) {
  struct heap_diag_table table;

  for (uintptr_t pc = 1; pc <= HEAP_DIAG_TABLE_SIZE + 5; pc++) {
    pbl_heap_alloc(&s_heap, 16, pc);
  }
  cl_assert_equal_i(heap_diag_collect(&s_heap, &table), 0);

  cl_assert_equal_i(table.count, HEAP_DIAG_TABLE_SIZE);
  cl_assert_equal_i(table.other_blocks, 5);
}

void test_heap_diag__large_block_after_a_full_table_is_kept(void) {
  struct heap_diag_table table;

  for (uintptr_t pc = 1; pc <= HEAP_DIAG_TABLE_SIZE + 5; pc++) {
    pbl_heap_alloc(&s_heap, 16, pc);
  }
  pbl_heap_alloc(&s_heap, 2000, 0x9000);
  cl_assert_equal_i(heap_diag_collect(&s_heap, &table), 0);
  heap_diag_table_top(&table);

  cl_assert_equal_i(table.callers[0].pc, 0x9000);
  cl_assert_equal_i(table.callers[0].blocks, 1);
}

void test_heap_diag__walk_reports_a_change(void) {
  struct pbl_heap_walk walk;
  struct pbl_heap_walk_block blocks[2];

  pbl_heap_alloc(&s_heap, 16, 1);
  pbl_heap_alloc(&s_heap, 16, 2);
  pbl_heap_walk_start(&s_heap, &walk);
  cl_assert_equal_i(pbl_heap_walk_next(&s_heap, &walk, blocks, 2), 2);
  pbl_heap_alloc(&s_heap, 16, 3);

  cl_assert_equal_i(pbl_heap_walk_next(&s_heap, &walk, blocks, 2), -EAGAIN);
}

void test_heap_diag__walk_reports_a_free_that_merges_blocks(void) {
  struct pbl_heap_walk walk;
  struct pbl_heap_walk_block blocks[2];

  void *first = pbl_heap_alloc(&s_heap, 16, 1);
  void *second = pbl_heap_alloc(&s_heap, 16, 2);
  pbl_heap_alloc(&s_heap, 16, 3);
  pbl_heap_free(&s_heap, first, 0);
  pbl_heap_walk_start(&s_heap, &walk);
  cl_assert_equal_i(pbl_heap_walk_next(&s_heap, &walk, blocks, 2), 2);
  pbl_heap_free(&s_heap, second, 0);

  cl_assert_equal_i(pbl_heap_walk_next(&s_heap, &walk, blocks, 2), -EAGAIN);
}

void test_heap_diag__walk_reports_a_realloc(void) {
  struct pbl_heap_walk walk;
  struct pbl_heap_walk_block blocks[2];

  void *first = pbl_heap_alloc(&s_heap, 16, 1);
  pbl_heap_alloc(&s_heap, 16, 2);
  pbl_heap_walk_start(&s_heap, &walk);
  cl_assert_equal_i(pbl_heap_walk_next(&s_heap, &walk, blocks, 2), 2);
  cl_assert(pbl_heap_realloc(&s_heap, first, 64, 4) != nullptr);

  cl_assert_equal_i(pbl_heap_walk_next(&s_heap, &walk, blocks, 2), -EAGAIN);
}

void test_heap_diag__walk_steps_through_every_block(void) {
  struct pbl_heap_walk walk;
  struct pbl_heap_walk_block blocks[3];
  int total = 0;
  int count;

  for (uintptr_t pc = 1; pc <= 7; pc++) {
    pbl_heap_alloc(&s_heap, 16, pc);
  }
  pbl_heap_walk_start(&s_heap, &walk);
  while ((count = pbl_heap_walk_next(&s_heap, &walk, blocks, 3)) > 0) {
    cl_assert(count <= 3);
    total += count;
  }

  cl_assert_equal_i(count, 0);
  cl_assert_equal_i(total, 8);
}
