/* SPDX-FileCopyrightText: 2026 Yusuf Sevim */
/* SPDX-License-Identifier: Apache-2.0 */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <pbl/analytics/analytics.h>
#include <pbl/analytics/backend.h>
#include <pbl/kernel/heap.h>
#include <pbl/services/time.h>

#include <clar.h>
#include <fake_sys_work.h>
#include <fake_work.h>
#include <system/reboot_reason.h>
#include <system/version.h>

const FirmwareMetadata TINTIN_METADATA = {};

static char s_logged[512];

void stub_log_internal(uint8_t log_level, const char *src_filename, int src_line_number,
                       const char *fmt, va_list args) {
  const size_t len = strlen(s_logged);
  vsnprintf(s_logged + len, sizeof(s_logged) - len, fmt, args);
}

RebootReasonCode reboot_reason_get_last_reboot_reason(void) {
  return RebootReasonCode_Unknown;
}

uint32_t time_get_uptime_seconds(void) {
  return 0;
}

size_t pbl_heap_min_headroom(const struct pbl_heap *heap) {
  return 1234;
}

void pbl_heap_reset_high_water_mark(struct pbl_heap *heap) {
}

void pbl_heap_stats(struct pbl_heap *heap, unsigned int *used, unsigned int *free,
                    unsigned int *max_free) {
  *used = 30000;
  *free = 5248;
  *max_free = 2992;
}

void pbl_analytics__native_init(void) {
}

void pbl_analytics__native_heartbeat(void) {
}

static void prv_set_signed(enum pbl_analytics_key key, int32_t value) {
}

static void prv_set_unsigned(enum pbl_analytics_key key, uint32_t value) {
}

static void prv_set_string(enum pbl_analytics_key key, const char *value) {
}

static void prv_timer(enum pbl_analytics_key key) {
}

static void prv_add(enum pbl_analytics_key key, int32_t amount) {
}

const struct pbl_analytics_backend_ops pbl_analytics__native_ops = {
  .set_signed = prv_set_signed,
  .set_unsigned = prv_set_unsigned,
  .set_string = prv_set_string,
  .timer_start = prv_timer,
  .timer_stop = prv_timer,
  .add = prv_add,
};

void test_analytics_heap_log__initialize(void) {
  s_logged[0] = '\0';
  fake_work_cleanup();
  fake_sys_work_callbacks_cleanup();
  pbl_analytics_init();
}

void test_analytics_heap_log__heartbeat_logs_kernel_heap(void) {
  fake_work_fire(fake_work_get_next());
  fake_sys_work_callbacks_invoke_pending();

  cl_assert(strstr(s_logged, "Kernel heap: used 30000 free 5248 max_free 2992 headroom 1234") !=
            nullptr);
}
