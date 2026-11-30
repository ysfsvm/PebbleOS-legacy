/* SPDX-FileCopyrightText: 2026 Yusuf Sevim */
/* SPDX-License-Identifier: Apache-2.0 */

#include <stdlib.h>
#include <string.h>

#include <pbl/drivers/audio.h>
#include <pbl/kernel/heap.h>
#include <pbl/services/mic_manager.h>
#include <pbl/util/size.h>

#include <clar.h>
#include <fake_mutex.h>
#include <fake_pbl_malloc.h>
#include <fake_sys_work.h>
#include <services/mic_manager/mic_source.h>

static const struct pbl_audio s_mic;
const struct pbl_audio *const MIC = &s_mic;

static struct pbl_audio_stream s_stream;
static bool s_running;
static unsigned int s_max_free;
static size_t s_received;
static int16_t s_buffer[320];

void pbl_heap_stats(struct pbl_heap *heap, unsigned int *used, unsigned int *free,
                    unsigned int *max_free) {
  *used = 0;
  *free = s_max_free;
  *max_free = s_max_free;
}

int pbl_audio_start(const struct pbl_audio *audio, const struct pbl_audio_stream *stream) {
  s_stream = *stream;
  s_running = true;
  return 0;
}

int pbl_audio_stop(const struct pbl_audio *audio) {
  s_running = false;
  return 0;
}

int pbl_audio_period_ready(const struct pbl_audio *audio, void *period) {
  return 0;
}

size_t pbl_audio_ring_bytes(const struct pbl_audio_stream *stream) {
  return stream->period_frames * stream->channels * sizeof(int16_t) * stream->periods;
}

void *pbl_audio_buf_alloc(size_t size) {
  return calloc(1, size);
}

void pbl_audio_buf_free(void *buf) {
  free(buf);
}

static void prv_handler(int16_t *samples, size_t sample_count, void *context) {
  s_received += sample_count;
}

void test_mic_source__initialize(void) {
  s_running = false;
  s_received = 0;
  s_max_free = 64 * 1024;
  fake_pbl_malloc_clear_tracking();
  fake_sys_work_callbacks_cleanup();
}

void test_mic_source__cleanup(void) {
  mic_source_stop();
  fake_malloc_set_largest_free_block(~0);
}

void test_mic_source__starts_without_a_free_block_for_the_queue(void) {
  s_max_free = 2992;
  fake_malloc_set_largest_free_block(2992);

  cl_assert(mic_source_start(prv_handler, nullptr, s_buffer, ARRAY_LENGTH(s_buffer)));
  cl_assert(s_running);
}

void test_mic_source__refuses_to_start_without_heap_for_the_packets(void) {
  s_max_free = 2047;
  fake_malloc_set_largest_free_block(2047);

  cl_assert(!mic_source_start(prv_handler, nullptr, s_buffer, ARRAY_LENGTH(s_buffer)));
  cl_assert(!s_running);
}

void test_mic_source__restarts_with_an_empty_queue(void) {
  int16_t period[320] = {0};
  const struct pbl_audio_pos pos = {0};

  cl_assert(mic_source_start(prv_handler, nullptr, s_buffer, ARRAY_LENGTH(s_buffer)));
  s_stream.period_done(MIC, period, &pos, s_stream.arg);
  mic_source_stop();
  cl_assert(mic_source_start(prv_handler, nullptr, s_buffer, ARRAY_LENGTH(s_buffer)));
  s_stream.period_done(MIC, period, &pos, s_stream.arg);
  fake_sys_work_callbacks_invoke_pending();

  cl_assert_equal_i(s_received, 320);
}

void test_mic_source__queue_takes_no_kernel_heap(void) {
  cl_assert(mic_source_start(prv_handler, nullptr, s_buffer, ARRAY_LENGTH(s_buffer)));

  cl_assert_equal_i(fake_pbl_malloc_num_net_allocs(), 0);
}

void test_mic_source__periods_reach_the_client(void) {
  int16_t period[320] = {0};
  const struct pbl_audio_pos pos = {0};

  cl_assert(mic_source_start(prv_handler, nullptr, s_buffer, ARRAY_LENGTH(s_buffer)));
  for (int i = 0; i < 4; i++) {
    s_stream.period_done(MIC, period, &pos, s_stream.arg);
    fake_sys_work_callbacks_invoke_pending();
  }

  cl_assert_equal_i(s_received, 4 * 320);
}
