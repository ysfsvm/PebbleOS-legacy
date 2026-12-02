/* SPDX-FileCopyrightText: 2026 Yusuf Sevim */
/* SPDX-License-Identifier: Apache-2.0 */

#include <string.h>

#include <pbl/kernel/heap.h>
#include <pbl/services/voice/voice_speex.h>

#include <clar.h>
#include <fake_mutex.h>
#include <fake_pbl_malloc.h>
#include <speex/speex.h>
#include <stubs_logging.h>

#define ENCODER_HEAP_BYTES (6600 + 2048)

const SpeexMode speex_wb_mode;

static unsigned int s_max_free;
static int s_bits_buffer_size;

void pbl_heap_stats(struct pbl_heap *heap, unsigned int *used, unsigned int *free,
                    unsigned int *max_free) {
  *used = 0;
  *free = s_max_free;
  *max_free = s_max_free;
}

void *speex_encoder_init(const SpeexMode *mode) {
  return pbl_zalloc_check(1676);
}

void speex_encoder_destroy(void *state) {
  pbl_free(state);
}

int speex_encoder_ctl(void *state, int request, void *ptr) {
  switch (request) {
    case SPEEX_GET_FRAME_SIZE:
      *(int *)ptr = 320;
      break;
    case SPEEX_GET_SAMPLING_RATE:
      *(int *)ptr = 16000;
      break;
    case SPEEX_GET_BITRATE:
      *(int *)ptr = 9800;
      break;
  }
  return 0;
}

void speex_bits_init(SpeexBits *bits) {
  cl_fail("speex_bits_init() takes 2000 bytes");
}

void speex_bits_init_buffer(SpeexBits *bits, void *buff, int buf_size) {
  memset(buff, 0xff, buf_size);
  s_bits_buffer_size = buf_size;
}

void speex_bits_destroy(SpeexBits *bits) {
}

void speex_bits_reset(SpeexBits *bits) {
}

int speex_bits_write(SpeexBits *bits, char *bytes, int max_len) {
  return 0;
}

int speex_encode_int(void *state, spx_int16_t *in, SpeexBits *bits) {
  return 1;
}

void speex_encode_stereo_int(spx_int16_t *data, int frame_size, SpeexBits *bits) {
}

void test_voice_speex__initialize(void) {
  fake_pbl_malloc_clear_tracking();
  s_max_free = 64 * 1024;
  s_bits_buffer_size = 0;
}

void test_voice_speex__cleanup(void) {
  voice_speex_deinit();
  fake_pbl_malloc_check_net_allocs();
}

void test_voice_speex__bit_buffer_holds_a_frame(void) {
  cl_assert(voice_speex_init());
  cl_assert_equal_i(s_bits_buffer_size, 320);
  cl_assert_equal_i(fake_pbl_malloc_num_net_allocs(), 3);
}

void test_voice_speex__no_block_fails_the_session(void) {
  s_max_free = ENCODER_HEAP_BYTES - 1;
  cl_assert(!voice_speex_init());
  cl_assert(!voice_speex_is_initialized());
  cl_assert_equal_i(fake_pbl_malloc_num_net_allocs(), 0);

  s_max_free = ENCODER_HEAP_BYTES;
  cl_assert(voice_speex_init());
}
