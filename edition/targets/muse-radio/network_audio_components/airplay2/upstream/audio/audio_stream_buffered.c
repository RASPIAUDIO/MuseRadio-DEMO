#include <errno.h>
#include <netinet/in.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "audio_receiver_internal.h"

#include "esp_heap_caps.h"
#ifdef MNCAST_BT
#include "esp_timer.h"
#endif
#include "freertos/idf_additions.h"
#include "esp_log.h"

#include "audio_crypto.h"
#include "network/socket_utils.h"

#define BUFFERED_AUDIO_PACKET_SIZE 8192
#define AUDIO_BUFFERED_STACK_SIZE  4096

static const char *TAG = "audio_buf";

// Read exact number of bytes, but keep waiting on timeout if paused
// Returns: positive = bytes read, 0 = connection closed, -1 = error
static ssize_t read_exact(audio_stream_t *stream, audio_receiver_state_t *state,
                          int sock, uint8_t *buf, size_t len) {
  size_t total = 0;
#ifdef MNCAST_BT
  int64_t last_progress = esp_timer_get_time();
#endif
  while (total < len && stream->running) {
    ssize_t n = recv(sock, buf + total, len - total, 0);
    if (n > 0) {
      total += (size_t)n;
#ifdef MNCAST_BT
      last_progress = esp_timer_get_time();
#endif
    } else if (n == 0) {
      // Connection closed by peer
      ESP_LOGI(TAG, "Buffered audio connection closed by peer");
      return 0;
    } else {
      // n < 0: error or timeout
      if (errno == EAGAIN || errno == EWOULDBLOCK) {
#ifdef MNCAST_BT
        // Short socket timeouts only poll the stop flag. Preserve the 30 s
        // inactivity policy and partial TCP packet across pauses and gaps.
        if (!stream->running) return -1;
        const int64_t now = esp_timer_get_time();
        if (!state->timing.playing) last_progress = now;
        if (now - last_progress < 30000000LL) continue;
#else
        // Timeout - if we're paused, keep waiting for resume
        if (!state->timing.playing) {
          // Still paused, keep the connection alive
          vTaskDelay(pdMS_TO_TICKS(100));
          continue;
        }
#endif
        // Playing but timed out - connection may be dead
        ESP_LOGW(TAG, "Buffered audio timeout while playing");
        return -1;
      }
      ESP_LOGE(TAG, "Buffered audio recv error: %d", errno);
      return -1;
    }
  }
  return stream->running ? (ssize_t)total : -1;
}

static void buffered_audio_task(void *pvParameters) {
  audio_stream_t *stream = (audio_stream_t *)pvParameters;
  audio_receiver_state_t *state = audio_stream_state(stream);

  while (stream->running) {
    struct sockaddr_in client_addr;
    socklen_t addr_len = sizeof(client_addr);

    int client_sock = accept(state->buffered_listen_socket,
                             (struct sockaddr *)&client_addr, &addr_len);
    if (client_sock < 0) {
      if (errno != EAGAIN && errno != EWOULDBLOCK && stream->running) {
        ESP_LOGE(TAG, "Buffered audio accept error: %d", errno);
      }
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }

    state->buffered_client_socket = client_sock;

#ifdef MNCAST_BT
    struct timeval tv = {.tv_sec = 0, .tv_usec = 100000};
    if (!stream->running ||
        setsockopt(client_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) != 0) {
      close(client_sock);
      state->buffered_client_socket = -1;
      continue;
    }
#else
    struct timeval tv = {.tv_sec = 30, .tv_usec = 0};
    setsockopt(client_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif

    // Socket receive buffer: match lwIP's TCP receive window so the kernel
    // buffer can hold exactly what the TCP window allows in flight.  A larger
    // SO_RCVBUF (e.g. the old 65536) accumulates stale audio data that must
    // drain through the RTP gates on every track skip, adding transition
    // latency.  Keeping it at TCP_WND ties both knobs to a single sdkconfig
    // value (CONFIG_LWIP_TCP_WND_DEFAULT).
    int rcvbuf = CONFIG_LWIP_TCP_WND_DEFAULT;
    setsockopt(client_sock, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));

    uint8_t *packet = state->buffered_recv_buffer;
    if (!packet) {
      packet = heap_caps_malloc(BUFFERED_AUDIO_PACKET_SIZE,
                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (!packet) {
        packet = malloc(BUFFERED_AUDIO_PACKET_SIZE);
      }
      if (!packet) {
        ESP_LOGE(TAG, "Failed to allocate buffered audio packet buffer");
        close(client_sock);
        state->buffered_client_socket = -1;
        continue;
      }
      state->buffered_recv_buffer = packet;
    }

    while (stream->running) {
      // Back-pressure: if buffer is nearly full, pause reading to let TCP
      // flow control slow down the sender. This prevents buffer overflow
      // and keeps frames in order.
      while (audio_buffer_is_nearly_full(&state->buffer) && stream->running) {
        vTaskDelay(pdMS_TO_TICKS(10));
      }

      uint8_t len_buf[2];
      if (read_exact(stream, state, client_sock, len_buf, 2) != 2) {
        break;
      }

      uint16_t data_len = (uint16_t)((len_buf[0] << 8) | len_buf[1]);
      if (data_len < 14 || data_len > BUFFERED_AUDIO_PACKET_SIZE) {
        ESP_LOGW(TAG, "Invalid buffered audio packet length: %u", data_len);
        break;
      }

      size_t packet_len = data_len - 2;
      if (read_exact(stream, state, client_sock, packet, packet_len) !=
          (ssize_t)packet_len) {
        break;
      }

      state->stats.packets_received++;
#ifdef MNCAST_BT
      int64_t work_start = esp_timer_get_time();
#endif

      uint32_t seq_no = (packet[1] << 16) | (packet[2] << 8) | packet[3];
      uint32_t timestamp =
          (packet[4] << 24) | (packet[5] << 16) | (packet[6] << 8) | packet[7];

      // Drop stale pre-seek/old-track packets before AES and AAC work.  The
      // bytes still have to be drained from TCP (done above), but they no
      // longer consume decoder time or enter the PCM ring buffer.
      if (!audio_stream_accept_timestamp(state, timestamp)) {
        state->stats.packets_dropped++;
        continue;
      }

      uint8_t *decrypted = state->decrypt_buffer;
      size_t decrypt_capacity = state->decrypt_buffer_size;
      if (!decrypted) {
        decrypted = packet + 12;
        decrypt_capacity = packet_len > 12 ? packet_len - 12 : 0;
      }

      int decrypted_len = audio_crypto_decrypt_buffered(
          &stream->encrypt, packet, packet_len, decrypted, decrypt_capacity);
      if (decrypted_len < 0) {
        state->stats.decrypt_errors++;
        state->stats.packets_dropped++;
        continue;
      }

      state->stats.last_seq = (uint16_t)(seq_no & 0xFFFF);
      state->stats.last_timestamp = timestamp;

      state->blocks_read++;
      state->blocks_read_in_sequence++;

      if (!audio_stream_process_accepted_frame(state, timestamp, decrypted,
                                               (size_t)decrypted_len)) {
        state->stats.packets_dropped++;
      }
#ifdef MNCAST_BT
      // Sum elapsed time in processing, separate from waiting for TCP.
      state->stats.tcp_work_us += (uint32_t)(esp_timer_get_time() - work_start);
#endif
    }

    close(client_sock);
    state->buffered_client_socket = -1;
  }

#ifdef MNCAST_BT
  // From task creation to exit only this task owns the two descriptors.
  // Never close a socket from the stop path while a recv is in flight.
  close(state->buffered_listen_socket);
  state->buffered_listen_socket = -1;
  __atomic_store_n(&state->buffered_task_handle, NULL, __ATOMIC_RELEASE);
#else
  state->buffered_task_handle = NULL;
#endif
  vTaskDeleteWithCaps(NULL);
}

static bool buffered_task_active(audio_receiver_state_t *state) {
  return __atomic_load_n(&state->buffered_task_handle, __ATOMIC_ACQUIRE) != NULL;
}

static bool buffered_wait_for_task_stopped(audio_receiver_state_t *state,
                                           int timeout_ticks) {
  while (buffered_task_active(state) && timeout_ticks-- > 0) {
    vTaskDelay(pdMS_TO_TICKS(50));
  }
  return !buffered_task_active(state);
}

static esp_err_t buffered_start(audio_stream_t *stream, uint16_t port) {
  audio_receiver_state_t *state = audio_stream_state(stream);
  if (stream->running) {
    ESP_LOGI(TAG, "Buffered audio already running, continuing");
    return ESP_OK;
  }
  if (buffered_task_active(state)) {
    ESP_LOGW(TAG, "Buffered audio task still stopping, waiting");
    if (!buffered_wait_for_task_stopped(state, 20)) {
      ESP_LOGW(TAG, "Buffered audio task still active");
      return ESP_ERR_INVALID_STATE;
    }
  }

  uint16_t bound_port = port;
  state->buffered_listen_socket =
      socket_utils_bind_tcp_listener(port, 1, true, &bound_port);
  if (state->buffered_listen_socket < 0) {
    return ESP_FAIL;
  }
  state->buffered_port = bound_port;

  stream->running = true;

  state->buffered_task_handle = NULL;
#ifdef MNCAST_BT
  // Keep the hot receive/decode stack off classic ESP32 PSRAM when possible.
  // Match UDP priority, below the I2S writer (9). Leave the network core free.
  BaseType_t task_ret = pdFAIL;
  if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) >=
      AUDIO_BUFFERED_STACK_SIZE + 20 * 1024) {
    task_ret = xTaskCreatePinnedToCoreWithCaps(
        buffered_audio_task, "buff_audio", AUDIO_BUFFERED_STACK_SIZE, stream,
        8, &state->buffered_task_handle, 1, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  }
  if (task_ret != pdPASS) {
    task_ret = xTaskCreatePinnedToCoreWithCaps(
        buffered_audio_task, "buff_audio", AUDIO_BUFFERED_STACK_SIZE, stream,
        8, &state->buffered_task_handle, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
#else
  BaseType_t task_ret =
      xTaskCreateWithCaps(buffered_audio_task, "buff_audio", AUDIO_BUFFERED_STACK_SIZE,
                          stream, 5, &state->buffered_task_handle,
                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
  if (task_ret != pdPASS || !state->buffered_task_handle) {
    ESP_LOGE(TAG, "Failed to create buffered audio task");
    close(state->buffered_listen_socket);
    state->buffered_listen_socket = -1;
    stream->running = false;
    return ESP_FAIL;
  }

  // Worst-case memory snapshot: buffered streaming is the heaviest concurrent
  // load (WiFi + lwip + decoder + PCM ring, plus BT controller resident on
  // squeezeamp-bt).  Use this to size WiFi/TCP buffers without risking OOM.
  ESP_LOGI(TAG,
           "Buffered start: free heap %lu internal (largest block %lu), "
           "%lu SPIRAM",
           (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
           (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
           (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

  return ESP_OK;
}

static void buffered_stop(audio_stream_t *stream) {
  audio_receiver_state_t *state = audio_stream_state(stream);
  if (!stream->running && !buffered_task_active(state)) {
    return;
  }

  stream->running = false;

#ifndef MNCAST_BT
  if (state->buffered_client_socket > 0) {
    close(state->buffered_client_socket);
    state->buffered_client_socket = -1;
  }

  if (state->buffered_listen_socket > 0) {
    close(state->buffered_listen_socket);
    state->buffered_listen_socket = -1;
  }
  if (!buffered_wait_for_task_stopped(state, 20)) {
    ESP_LOGW(TAG, "Buffered audio task did not exit within timeout");
    return;
  }
#else
  // Do not free the decoder from audio_receiver_stop until the producer
  // has finished its last decode. accept is non-blocking and recv polls.
  while (!buffered_wait_for_task_stopped(state, 20)) {
    ESP_LOGW(TAG, "Waiting for buffered audio worker");
  }
#endif

  if (state->buffered_recv_buffer) {
    heap_caps_free(state->buffered_recv_buffer);
    state->buffered_recv_buffer = NULL;
  }

  state->buffered_port = 0;
}

static uint16_t buffered_get_port(audio_stream_t *stream) {
  audio_receiver_state_t *state = audio_stream_state(stream);
  return state->buffered_port;
}

static bool buffered_is_running(audio_stream_t *stream) {
  return stream->running;
}

static void buffered_destroy(audio_stream_t *stream) {
  if (!stream) {
    return;
  }

  buffered_stop(stream);
  audio_receiver_state_t *state = audio_stream_state(stream);
  if (state->buffered_task_handle) {
    ESP_LOGW(TAG, "Leaking buffered stream because task shutdown timed out");
    return;
  }
  free(stream);
}

const audio_stream_ops_t audio_stream_buffered_ops = {
    .start = buffered_start,
    .stop = buffered_stop,
    .receive_packet = NULL,
    .decrypt_payload = NULL,
    .get_port = buffered_get_port,
    .is_running = buffered_is_running,
    .destroy = buffered_destroy};
