#include "MuseTransition.h"
#include "UsbAudioService.h"
#include "MuseIdle.h"
#include "AudioModeController.h"
#if ENABLE_MUSE_NETWORK_AUDIO
#include "NetworkAudioService.h"
#endif

#ifndef ENABLE_USB_AUDIO
#define ENABLE_USB_AUDIO 0
#endif

#ifndef ENABLE_USB_MIC
#define ENABLE_USB_MIC 0
#endif

#if ENABLE_USB_AUDIO

#include <atomic>
#include <cstring>
#if ENABLE_MUSE_LMS
#include <mutex>
#include "MuseDuplex.h"
#include "MuseHA.h"
#include "MuseCalibration.h"
#endif

#include "DebugLog.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "usb_device_uac.h"

namespace {
constexpr uint32_t SAMPLE_RATE = 44100;
constexpr uint8_t CHANNELS = 2;
constexpr uint32_t INACTIVE_TIMEOUT_MS = 1500;
constexpr size_t PCM_FRAME_BYTES = CHANNELS * sizeof(int16_t);
constexpr uint32_t PCM_BYTES_PER_SECOND = SAMPLE_RATE * PCM_FRAME_BYTES;
constexpr size_t PCM_BLOCK_BYTES = 2048;
constexpr size_t PCM_BLOCK_TARGET_BYTES = (SAMPLE_RATE * PCM_FRAME_BYTES * 10) / 1000;
constexpr size_t PCM_WRITE_TARGET_BYTES = (SAMPLE_RATE * PCM_FRAME_BYTES * 20) / 1000;
constexpr uint32_t PCM_PREBUFFER_BYTES = (SAMPLE_RATE * PCM_FRAME_BYTES * 90) / 1000;
constexpr uint32_t PCM_DISPLAY_SAFE_BUFFER_MS = 60;
constexpr size_t PCM_BLOCK_COUNT = 128;
constexpr UBaseType_t PCM_OUTPUT_TASK_PRIORITY = 6;
constexpr BaseType_t PCM_OUTPUT_TASK_CORE = 0;
#if ENABLE_MUSE_LMS
// Keep draining RX while the AAC decoder owns core 1. This task blocks in
// i2s_channel_read and yields each round, below USB output priority (6).
constexpr UBaseType_t MONITOR_TASK_PRIORITY = 5;
constexpr BaseType_t MONITOR_TASK_CORE = 0;
#else
constexpr UBaseType_t MONITOR_TASK_PRIORITY = 2;
constexpr BaseType_t MONITOR_TASK_CORE = 1;
#endif
constexpr UBaseType_t EVENT_TASK_PRIORITY = 4;
constexpr BaseType_t EVENT_TASK_CORE = 1;
constexpr uint16_t HID_USAGE_CONSUMER_VOLUME_INCREMENT = 0x00E9;
constexpr uint16_t HID_USAGE_CONSUMER_VOLUME_DECREMENT = 0x00EA;
constexpr uint16_t HID_USAGE_CONSUMER_MUTE = 0x00E2;

struct PcmBlockRef {
  uint16_t index;
  uint16_t len;
};

struct QueuedEvent {
  UsbAudioEvent event;
  uint32_t value;
  char text[40];
};

Audio* s_audio = nullptr;
UsbAudioEventHandler s_handler = nullptr;
TaskHandle_t s_pcmTask = nullptr;
TaskHandle_t s_monitorTask = nullptr;
TaskHandle_t s_eventTask = nullptr;
std::atomic<bool> s_started(false);
std::atomic<bool> s_active(false);
std::atomic<bool> s_silenced(false);
std::atomic<bool> s_usbSignal(false);
std::atomic<bool> s_pcmOutputEnabled(false);
std::atomic<bool> s_outputModeReady(false);
std::atomic<bool> s_prebufferReady(false);
std::atomic<uint32_t> s_lastPcmMs(0);
std::atomic<uint32_t> s_bufferedBytes(0);
std::atomic<uint32_t> s_droppedBytes(0);
std::atomic<uint32_t> s_underrunCount(0);
std::atomic<uint32_t> s_uacBytesRead(0);
std::atomic<uint32_t> s_micBytesSent(0);
std::atomic<uint32_t> s_micShortReads(0);
std::atomic<uint32_t> s_micGateFrames(0);
std::atomic<uint32_t> s_i2sWriteMaxUs(0);
std::atomic<uint32_t> s_hostVolume(100);
std::atomic<bool> s_micNoiseGateEnabled(false);
std::atomic<uint32_t> s_micNoiseGateOpenThreshold(500);
std::atomic<uint32_t> s_micNoiseGateCloseThreshold(220);
uint8_t* s_pcmBlocks = nullptr;
uint8_t* s_pcmWriteBuffer = nullptr;
QueueHandle_t s_pcmFreeQueue = nullptr;
QueueHandle_t s_pcmFillQueue = nullptr;
QueueHandle_t s_eventQueue = nullptr;
StaticQueue_t* s_pcmFreeQueueStruct = nullptr;
StaticQueue_t* s_pcmFillQueueStruct = nullptr;
uint8_t* s_pcmFreeQueueStorage = nullptr;
uint8_t* s_pcmFillQueueStorage = nullptr;
uint16_t s_pendingIndex = 0;
uint16_t s_pendingLen = 0;
bool s_hasPendingBlock = false;
String s_deviceName;

void dispatchEvent(const QueuedEvent& item)
{
  if (s_handler) {
    s_handler(item.event, item.value, item.text[0] ? item.text : nullptr);
  }

  if (item.event == UsbAudioEvent::Active) {
    s_outputModeReady = true;
  }
}

void eventTask(void*)
{
  while (true) {
    QueuedEvent item = {};
    if (xQueueReceive(s_eventQueue, &item, portMAX_DELAY) == pdTRUE) {
      dispatchEvent(item);
    }
  }
}

bool startEventTask()
{
  if (s_eventTask) return true;

  if (!s_eventQueue) {
    s_eventQueue = xQueueCreate(16, sizeof(QueuedEvent));
    if (!s_eventQueue) {
      debugPrintf("[usb-audio] event queue create failed\n");
      return false;
    }
  }

  const BaseType_t rc = xTaskCreatePinnedToCore(eventTask, "usb_audio_evt", 4096,
                                                nullptr, EVENT_TASK_PRIORITY,
                                                &s_eventTask, EVENT_TASK_CORE);
  if (rc != pdPASS) {
    debugPrintf("[usb-audio] event task create failed rc=%ld\n", (long)rc);
    s_eventTask = nullptr;
    return false;
  }
  return true;
}

void emit(UsbAudioEvent event, uint32_t value = 0, const char* text = nullptr)
{
  QueuedEvent item = {};
  item.event = event;
  item.value = value;
  if (text) {
    strlcpy(item.text, text, sizeof(item.text));
  }

  if (s_eventQueue) {
    if (xQueueSend(s_eventQueue, &item, 0) == pdTRUE) {
      return;
    }
    debugPrintf("[usb-audio] event queue full\n");
  }

  dispatchEvent(item);
}

void addBufferedBytes(uint32_t bytes)
{
  s_bufferedBytes.fetch_add(bytes);
}

void removeBufferedBytes(uint32_t bytes)
{
  uint32_t current = s_bufferedBytes.load();
  while (true) {
    const uint32_t next = (current > bytes) ? (current - bytes) : 0;
    if (s_bufferedBytes.compare_exchange_weak(current, next)) {
      return;
    }
  }
}

void addDroppedBytes(uint32_t bytes)
{
  s_droppedBytes.fetch_add(bytes);
}

void addUnderrun()
{
  s_underrunCount.fetch_add(1);
}

uint32_t bufferedMsFromBytes(uint32_t bytes)
{
  return (uint32_t)(((uint64_t)bytes * 1000ULL) / PCM_BYTES_PER_SECOND);
}

void updateMaxUs(uint32_t value)
{
  uint32_t current = s_i2sWriteMaxUs.load();
  while (value > current && !s_i2sWriteMaxUs.compare_exchange_weak(current, value)) {
  }
}

void buildDeviceName()
{
  if (s_deviceName.length() != 0) return;
  const uint32_t suffix = (uint32_t)(ESP.getEfuseMac() & 0xFFFF);
  char name[24];
  snprintf(name, sizeof(name), "Muse Radio-%04X", (unsigned)suffix);
  s_deviceName = name;
}

bool ensurePcmQueue()
{
  if (s_pcmFreeQueue && s_pcmFillQueue && s_pcmBlocks) return true;

  s_pcmBlocks = (uint8_t*)heap_caps_malloc(PCM_BLOCK_BYTES * PCM_BLOCK_COUNT,
                                           MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!s_pcmBlocks) {
    s_pcmBlocks = (uint8_t*)heap_caps_malloc(PCM_BLOCK_BYTES * PCM_BLOCK_COUNT,
                                             MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  }
  if (!s_pcmBlocks) {
    s_pcmBlocks = (uint8_t*)malloc(PCM_BLOCK_BYTES * PCM_BLOCK_COUNT);
  }

  s_pcmWriteBuffer = (uint8_t*)heap_caps_malloc(PCM_WRITE_TARGET_BYTES + PCM_FRAME_BYTES,
                                                MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!s_pcmWriteBuffer) {
    s_pcmWriteBuffer = (uint8_t*)malloc(PCM_WRITE_TARGET_BYTES + PCM_FRAME_BYTES);
  }

  s_pcmFreeQueueStruct = (StaticQueue_t*)heap_caps_malloc(sizeof(StaticQueue_t),
                                                          MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  s_pcmFillQueueStruct = (StaticQueue_t*)heap_caps_malloc(sizeof(StaticQueue_t),
                                                          MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  s_pcmFreeQueueStorage = (uint8_t*)heap_caps_malloc(PCM_BLOCK_COUNT * sizeof(uint16_t),
                                                     MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  s_pcmFillQueueStorage = (uint8_t*)heap_caps_malloc(PCM_BLOCK_COUNT * sizeof(PcmBlockRef),
                                                     MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

  if (!s_pcmBlocks || !s_pcmWriteBuffer || !s_pcmFreeQueueStruct || !s_pcmFillQueueStruct ||
      !s_pcmFreeQueueStorage || !s_pcmFillQueueStorage) {
    debugPrintf("[usb-audio] PCM queue allocation failed\n");
    return false;
  }

  s_pcmFreeQueue = xQueueCreateStatic(PCM_BLOCK_COUNT, sizeof(uint16_t),
                                      s_pcmFreeQueueStorage, s_pcmFreeQueueStruct);
  s_pcmFillQueue = xQueueCreateStatic(PCM_BLOCK_COUNT, sizeof(PcmBlockRef),
                                      s_pcmFillQueueStorage, s_pcmFillQueueStruct);
  if (!s_pcmFreeQueue || !s_pcmFillQueue) {
    debugPrintf("[usb-audio] PCM queue create failed\n");
    return false;
  }

  for (uint16_t i = 0; i < PCM_BLOCK_COUNT; i++) {
    xQueueSend(s_pcmFreeQueue, &i, 0);
  }

  debugPrintf("[usb-audio] PCM queue ready blocks=%u bytes=%u storage=%p\n",
              (unsigned)PCM_BLOCK_COUNT,
              (unsigned)(PCM_BLOCK_BYTES * PCM_BLOCK_COUNT),
              (void*)s_pcmBlocks);
  return true;
}

void applyMicNoiseGate(uint8_t* buf, size_t len)
{
#if ENABLE_USB_MIC
  static int32_t gateGainQ15 = 32768;
  static uint32_t holdFrames = 0;
  constexpr int32_t GATE_FULL_Q15 = 32768;
  constexpr int32_t GATE_FLOOR_Q15 = 4096; // -18 dB floor: reduce idle hiss without hard muting.
  constexpr uint32_t GATE_HOLD_MS = 120;

  if (!s_micNoiseGateEnabled.load() || !buf || len < sizeof(int16_t)) {
    gateGainQ15 = GATE_FULL_Q15;
    holdFrames = 0;
    return;
  }

  const size_t sampleCount = len / sizeof(int16_t);
  const size_t frameCount = sampleCount / CHANNELS;
  if (sampleCount == 0 || frameCount == 0) return;

  int16_t* samples = reinterpret_cast<int16_t*>(buf);
  uint32_t peak = 0;
  uint64_t sumAbs = 0;
  for (size_t i = 0; i < sampleCount; i++) {
    const int32_t value = samples[i];
    const uint32_t absValue = (uint32_t)(value < 0 ? -value : value);
    if (absValue > peak) peak = absValue;
    sumAbs += absValue;
  }

  const uint32_t avgAbs = (uint32_t)(sumAbs / sampleCount);
  uint32_t openThreshold = s_micNoiseGateOpenThreshold.load();
  uint32_t closeThreshold = s_micNoiseGateCloseThreshold.load();
  if (openThreshold < 50) openThreshold = 50;
  if (closeThreshold >= openThreshold) closeThreshold = openThreshold / 2;

  int32_t targetQ15 = gateGainQ15;
  if (peak >= openThreshold || avgAbs >= (openThreshold / 3)) {
    holdFrames = (SAMPLE_RATE * GATE_HOLD_MS) / 1000;
    targetQ15 = GATE_FULL_Q15;
  } else if (holdFrames > 0) {
    holdFrames = holdFrames > frameCount ? holdFrames - frameCount : 0;
    targetQ15 = GATE_FULL_Q15;
  } else if (peak <= closeThreshold && avgAbs <= (closeThreshold / 3)) {
    targetQ15 = GATE_FLOOR_Q15;
  }

  if (targetQ15 > gateGainQ15) {
    const int32_t step = (targetQ15 - gateGainQ15 + 1) / 2;
    gateGainQ15 += step > 0 ? step : 1;
  } else if (targetQ15 < gateGainQ15) {
    const int32_t step = (gateGainQ15 - targetQ15 + 23) / 24;
    gateGainQ15 -= step > 0 ? step : 1;
  }

  if (gateGainQ15 >= 32700) return;

  for (size_t i = 0; i < sampleCount; i++) {
    const int32_t scaled = ((int32_t)samples[i] * gateGainQ15) >> 15;
    samples[i] = (int16_t)scaled;
  }
  s_micGateFrames.fetch_add((uint32_t)frameCount);
#else
  (void)buf;
  (void)len;
#endif
}

void releasePendingBlock()
{
  if (!s_hasPendingBlock || !s_pcmFreeQueue) return;
  xQueueSend(s_pcmFreeQueue, &s_pendingIndex, 0);
  s_pendingIndex = 0;
  s_pendingLen = 0;
  s_hasPendingBlock = false;
}

bool flushPendingBlock()
{
  if (!s_hasPendingBlock || s_pendingLen == 0 || !s_pcmFillQueue) return true;

  PcmBlockRef item = { s_pendingIndex, (uint16_t)(s_pendingLen - (s_pendingLen % PCM_FRAME_BYTES)) };
  if (item.len == 0) {
    releasePendingBlock();
    return true;
  }

  if (xQueueSend(s_pcmFillQueue, &item, 0) != pdTRUE) {
    addDroppedBytes(item.len);
    releasePendingBlock();
    return false;
  }

  addBufferedBytes(item.len);
  s_pendingIndex = 0;
  s_pendingLen = 0;
  s_hasPendingBlock = false;
  return true;
}

void drainPcmQueue()
{
  if (!s_pcmFreeQueue || !s_pcmFillQueue) return;

  releasePendingBlock();
  PcmBlockRef item = {};
  while (xQueueReceive(s_pcmFillQueue, &item, 0) == pdTRUE) {
    xQueueSend(s_pcmFreeQueue, &item.index, 0);
  }
  s_bufferedBytes = 0;
}

void emitActive()
{
  s_lastPcmMs = millis();
  if (!s_pcmOutputEnabled.exchange(true)) {
    s_outputModeReady = false;
    s_prebufferReady = false;
  }
  if (!s_active.exchange(true)) {
    emit(UsbAudioEvent::Active, 0, usbAudioDeviceName());
  }
}

void emitInactive(const char* text = "Radio resumes")
{
  s_pcmOutputEnabled = false;
  s_outputModeReady = false;
  s_prebufferReady = false;
  drainPcmQueue();
  if (s_active.exchange(false)) {
    emit(UsbAudioEvent::Inactive, 0, text);
  }
}

#if ENABLE_MUSE_LMS
// Adaptive OUT. Leave ordinary blocks bit-exact. When clocks drift past
// the queue dead band, spread a one-frame correction over the whole block.
// Go backwards on expansion so an in-place write never clobbers its input.
static size_t adaptUsbFrames(size_t bytes) {
  const size_t n = bytes / PCM_FRAME_BYTES;
  const uint32_t ms = usbAudioBufferedMs();
  if (n < 4 || (ms >= 40 && ms <= 110)) return bytes;
  const bool expand = ms < 40;
  const int count = expand ? n + 1 : n - 1;
  int16_t* pcm = reinterpret_cast<int16_t*>(s_pcmWriteBuffer);
  for (int step = 0; step < count; ++step) {
    const int i = expand ? count - 1 - step : step;
    const int pos = i * (n - 1);
    const int lo = pos / (count - 1), fract = pos % (count - 1);
    for (int c = 0; c < 2; ++c) {
      const int x = pcm[2 * lo + c];
      const int y = fract ? pcm[2 * (lo + 1) + c] : x;
      pcm[2 * i + c] = x + (y - x) * fract / (count - 1);
    }
  }
  return count * PCM_FRAME_BYTES;
}
#endif

void pcmOutputTask(void*)
{
  debugPrintf("[usb-audio] PCM output task started\n");

  while (true) {
    if (!s_pcmOutputEnabled.load()) {
      drainPcmQueue();
      vTaskDelay(10 / portTICK_PERIOD_MS);
      continue;
    }

    if (!s_outputModeReady.load()) {
      vTaskDelay(2 / portTICK_PERIOD_MS);
      continue;
    }

    if (!audioModeAllows(AudioMode::UsbAudio)) {
      // Keep consuming live host packets, without touching the producer's
      // partial block. A new USB lease starts with a fresh prebuffer.
      s_prebufferReady = false;
      PcmBlockRef skipped = {};
      if (xQueueReceive(s_pcmFillQueue, &skipped, pdMS_TO_TICKS(10)) == pdTRUE) {
        removeBufferedBytes(skipped.len);
        xQueueSend(s_pcmFreeQueue, &skipped.index, 0);
      }
      continue;
    }

    if (!s_prebufferReady.load()) {
      if (s_bufferedBytes.load() < PCM_PREBUFFER_BYTES) {
        vTaskDelay(2 / portTICK_PERIOD_MS);
        continue;
      }
      s_prebufferReady = true;
    }

    size_t writeLen = 0;
    while (writeLen < PCM_WRITE_TARGET_BYTES) {
      PcmBlockRef item = {};
      const TickType_t waitTicks = (writeLen == 0) ? (20 / portTICK_PERIOD_MS) : 0;
      if (xQueueReceive(s_pcmFillQueue, &item, waitTicks) != pdTRUE) {
        break;
      }

      const size_t len = item.len - (item.len % PCM_FRAME_BYTES);
      if (len > 0 && item.index < PCM_BLOCK_COUNT) {
        const size_t copyLen = min(len, PCM_WRITE_TARGET_BYTES - writeLen);
        memcpy(s_pcmWriteBuffer + writeLen,
               s_pcmBlocks + ((size_t)item.index * PCM_BLOCK_BYTES),
               copyLen);
        writeLen += copyLen;
        removeBufferedBytes((uint32_t)len);
        if (copyLen < len) {
          addDroppedBytes((uint32_t)(len - copyLen));
        }
      }
      xQueueSend(s_pcmFreeQueue, &item.index, 0);
    }

    if (!audioModeAllows(AudioMode::UsbAudio)) {
      s_prebufferReady = false;
      continue;
    }
    if (writeLen == 0) {
#if ENABLE_MUSE_LMS
      // The speaker queue drains well before the 1.5 s source timeout.
      // An empty queue is expected after SET_INTERFACE(0). A stalled
      // open endpoint must still count, even when the host is muted.
      if (muse_usb_speaker_open()) addUnderrun();
#else
      addUnderrun();
#endif
      s_prebufferReady = false;
      continue;
    }

    if (s_audio) {
#if ENABLE_MUSE_LMS
      writeLen = adaptUsbFrames(writeLen);
#endif
      // Keep the clock and the buffer running, but play nothing.
      if (s_silenced.load(std::memory_order_relaxed)) {
        memset(s_pcmWriteBuffer, 0, writeLen);
      } else if (!s_usbSignal.load(std::memory_order_relaxed) &&
                 MuseIdle::hasSignal(reinterpret_cast<const int16_t*>(s_pcmWriteBuffer), writeLen / 2)) {
        s_usbSignal.store(true, std::memory_order_relaxed);
      }
      size_t offset = 0;
      while (offset < writeLen && audioModeAllows(AudioMode::UsbAudio)) {
        const uint32_t writeStartUs = micros();
#if ENABLE_MUSE_NETWORK_AUDIO
        const size_t written = networkAudioWriteUsbPCM(*s_audio, s_pcmWriteBuffer + offset,
                                                       writeLen - offset, SAMPLE_RATE, CHANNELS);
#else
        const size_t written = s_audio->writeRawPCM16(s_pcmWriteBuffer + offset,
                                                      writeLen - offset,
                                                      SAMPLE_RATE, CHANNELS, static_cast<uint8_t>(AudioMode::UsbAudio));
#endif
        updateMaxUs((uint32_t)(micros() - writeStartUs));
        if (written == 0) {
          addUnderrun();
          s_prebufferReady = false;
          static uint32_t lastWarnMs = 0;
          const uint32_t nowMs = millis();
          if ((int32_t)(nowMs - lastWarnMs) > 1000) {
            lastWarnMs = nowMs;
            debugPrintf("[usb-audio] pcm write stalled at %u/%u buffered=%u\n",
                        (unsigned)offset, (unsigned)writeLen,
                        (unsigned)s_bufferedBytes.load());
          }
          break;
        }
        offset += written;
      }
    }
  }
}

bool startPcmOutputTask()
{
  if (s_pcmTask) return true;
  if (!ensurePcmQueue()) return false;

#if ENABLE_MUSE_NETWORK_AUDIO
  // This long-lived worker only moves PCM between the USB queue and I2S.
  const BaseType_t rc = xTaskCreatePinnedToCoreWithCaps(pcmOutputTask, "usb_audio_pcm", 8192,
      nullptr, PCM_OUTPUT_TASK_PRIORITY, &s_pcmTask, PCM_OUTPUT_TASK_CORE,
      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  const BaseType_t rc = xTaskCreatePinnedToCore(pcmOutputTask, "usb_audio_pcm", 8192,
                                                nullptr, PCM_OUTPUT_TASK_PRIORITY,
                                                &s_pcmTask, PCM_OUTPUT_TASK_CORE);
#endif
  if (rc != pdPASS) {
    debugPrintf("[usb-audio] PCM task create failed rc=%ld\n", (long)rc);
    s_pcmTask = nullptr;
    return false;
  }
  return true;
}

void queuePcmBlock(const uint8_t* data, size_t len)
{
  if (!data || len == 0 || !ensurePcmQueue()) return;

  size_t offset = 0;
  while (offset < len) {
    if (!s_hasPendingBlock) {
      uint16_t index = 0;
      if (xQueueReceive(s_pcmFreeQueue, &index, 0) != pdTRUE) {
        addDroppedBytes((uint32_t)(len - offset));
        static uint32_t lastWarnMs = 0;
        const uint32_t nowMs = millis();
        if ((int32_t)(nowMs - lastWarnMs) > 1000) {
          lastWarnMs = nowMs;
          debugPrintf("[usb-audio] pcm queue full fill=%u free=%u buffered=%u dropped=%u\n",
                      (unsigned)uxQueueMessagesWaiting(s_pcmFillQueue),
                      (unsigned)uxQueueMessagesWaiting(s_pcmFreeQueue),
                      (unsigned)s_bufferedBytes.load(),
                      (unsigned)s_droppedBytes.load());
        }
        return;
      }
      s_pendingIndex = index;
      s_pendingLen = 0;
      s_hasPendingBlock = true;
    }

    const size_t space = PCM_BLOCK_TARGET_BYTES - s_pendingLen;
    const size_t chunk = min(space, len - offset);
    const size_t payload = chunk - (chunk % PCM_FRAME_BYTES);
    if (payload == 0) {
      return;
    }

    memcpy(s_pcmBlocks + ((size_t)s_pendingIndex * PCM_BLOCK_BYTES) + s_pendingLen,
           data + offset, payload);
    s_pendingLen += payload;
    offset += payload;

    if (s_pendingLen >= PCM_BLOCK_TARGET_BYTES && !flushPendingBlock()) {
      return;
    }
  }
}

esp_err_t uacOutputCb(uint8_t* buf, size_t len, void*)
{
  if (!buf || len == 0) return ESP_OK;
  s_uacBytesRead.fetch_add((uint32_t)len);
#if ENABLE_MUSE_LMS
  // Capture before local output ownership or volume changes. A Sendspin
  // announcement can own the speaker without replacing the PC's input.
  MuseDuplex::control.usbPacketMs=millis();
  if (MuseDuplex::control.accepts(MuseDuplex::Mode::Usb))
    MuseDuplex::push(MuseDuplex::Mode::Usb,buf,len,MuseDuplex::control.generation.load());
#endif
  static bool firstOutputLogged = false;
  if (!firstOutputLogged) {
    firstOutputLogged = true;
    debugPrintf("[usb-audio] first speaker packet len=%u\n", (unsigned)len);
  }
  emitActive();
  queuePcmBlock(buf, len);
  return ESP_OK;
}

#if ENABLE_MUSE_LMS
// Count non-silent blocks before the host's mixer. No samples are retained.
static std::atomic<uint32_t> micSignalBlocks{0};
// One ES8388 reader at a time. USB owns capture while the PC is polling.
// Otherwise the monitor pumps the same clock-following adapter, never I2S TX.
static std::mutex micReader;
static std::atomic<uint32_t> lastMicPoll{0};
static void pumpNetworkMic() {
  using namespace MuseDuplex;
  auto requested=[] { return MuseRoom::running() || control.accepts(Mode::Mic) || MuseHA::wantsSamples(); };
  if (!s_audio || !requested() || millis()-lastMicPoll.load()<50) return;
  static uint8_t block[480*PCM_FRAME_BYTES];
  const uint32_t ticket=control.generation.load();
  std::unique_lock<std::mutex> guard(micReader,std::try_to_lock);
  if (!guard || millis()-lastMicPoll.load()<50 || !requested()) return;
  if (MuseRoom::running()) {
    const unsigned rate=s_audio->museClock();
    if (!MuseRoom::supported(rate)) { MuseRoom::interrupt(MuseRoom::Status::Clock); return; }
    const size_t count=millis()-MuseMix::lastProgram.load()>180 ? 256 : rate/100;
    const auto bytes=s_audio->readRawPCM16(block,count*PCM_FRAME_BYTES,rate,CHANNELS);
    if (bytes) MuseRoom::input(rate,block,bytes);
    return;  // Local calibration never feeds the wake detector, USB or Sendspin.
  }
  // For local detection, consume the same clock as the speaker. Do not
  // resample 48 -> 44.1 -> 16 kHz. USB and shared mic PCM stay at 44.1.
  const bool native48=!control.accepts(Mode::Mic) && s_audio->museClock()==48000;
  const auto bytes=s_audio->readRawPCM16(block,native48 ? sizeof(block) : PCM_BLOCK_TARGET_BYTES,
                                        native48 ? 48000 : SAMPLE_RATE,CHANNELS);
  if (bytes) {
    // Keep host noise-gate settings out of local detection and AEC.
    MuseHA::microphone(block,bytes,native48);
    if (native48) return;
    applyMicNoiseGate(block,bytes);
    push(Mode::Mic,block,bytes,ticket);
  }
}
#endif
esp_err_t uacInputCb(uint8_t* buf, size_t len, size_t* bytesRead, void*)
{
  if (!buf || !bytesRead) return ESP_ERR_INVALID_ARG;
  size_t readLen = 0;
#if ENABLE_USB_MIC
  if (s_audio && len > 0) {
#if ENABLE_MUSE_LMS
    lastMicPoll=millis();
    std::lock_guard<std::mutex> guard(micReader);
    if (MuseRoom::running()) MuseRoom::interrupt(MuseRoom::Status::Busy);
    const auto ticket=MuseDuplex::control.generation.load();
#endif
    readLen = s_audio->readRawPCM16(buf, len, SAMPLE_RATE, CHANNELS);
    if (readLen > 0) {
#if ENABLE_MUSE_LMS
      MuseHA::microphone(buf,readLen);
#endif
      applyMicNoiseGate(buf, readLen);
#if ENABLE_MUSE_LMS
      MuseDuplex::push(MuseDuplex::Mode::Mic,buf,readLen,ticket);
      for (size_t i = 0; i < readLen; ++i) {
        if (buf[i]) { micSignalBlocks.fetch_add(1, std::memory_order_relaxed); break; }
      }
#endif
    }
  }
#endif
  if (readLen < len) {
    memset(buf + readLen, 0, len - readLen);
    s_micShortReads.fetch_add(1);
  }
  *bytesRead = len;
  s_micBytesSent.fetch_add((uint32_t)len);
  return ESP_OK;
}

void uacSetMuteCb(uint32_t mute, void*)
{
  debugPrintf("[usb-audio] mute=%lu\n", (unsigned long)mute);
  emit(UsbAudioEvent::Mute, mute ? 1 : 0, nullptr);
}

void uacSetVolumeCb(uint32_t volume, void*)
{
  if (volume > 100) volume = 100;
  s_hostVolume = volume;
  debugPrintf("[usb-audio] volume=%lu\n", (unsigned long)volume);
  emit(UsbAudioEvent::Volume, volume, nullptr);
}

void monitorTask(void*)
{
  while (true) {
    const uint32_t nowMs = millis();
    if (s_active.load()) {
      const uint32_t last = s_lastPcmMs.load();
      if (last != 0 && (int32_t)(nowMs - last) > (int32_t)INACTIVE_TIMEOUT_MS) {
        flushPendingBlock();
        emitInactive("Radio resumes");
      }
    }
    static uint32_t lastLogMs = 0;
    static uint32_t lastUacBytes = 0;
    static uint32_t lastMicBytes = 0;
    static uint32_t lastMicGateFrames = 0;
    static uint32_t lastDropped = 0;
    static uint32_t lastUnderruns = 0;
    const uint32_t micBytes = s_micBytesSent.load();
    if ((s_active.load() || micBytes != lastMicBytes) && (int32_t)(nowMs - lastLogMs) > 2000) {
      const uint32_t uacBytes = s_uacBytesRead.load();
      const uint32_t dropped = s_droppedBytes.load();
      const uint32_t underruns = s_underrunCount.load();
      const uint32_t bufferedBytes = s_bufferedBytes.load();
      const uint32_t i2sMaxUs = s_i2sWriteMaxUs.exchange(0);
      const uint32_t micGateFrames = s_micGateFrames.load();
      lastLogMs = nowMs;
      debugPrintf("[usb-audio] stats uac=%u +%u mic=%u +%u mic_short=%u mic_gate_frames=%u +%u buffer=%ums dropped=%u +%u underruns=%u +%u i2s_max_us=%u volume=%u fill=%u free=%u\n",
                  (unsigned)uacBytes,
                  (unsigned)(uacBytes - lastUacBytes),
                  (unsigned)micBytes,
                  (unsigned)(micBytes - lastMicBytes),
                  (unsigned)s_micShortReads.load(),
                  (unsigned)micGateFrames,
                  (unsigned)(micGateFrames - lastMicGateFrames),
                  (unsigned)bufferedMsFromBytes(bufferedBytes),
                  (unsigned)dropped,
                  (unsigned)(dropped - lastDropped),
                  (unsigned)underruns,
                  (unsigned)(underruns - lastUnderruns),
                  (unsigned)i2sMaxUs,
                  (unsigned)s_hostVolume.load(),
                  s_pcmFillQueue ? (unsigned)uxQueueMessagesWaiting(s_pcmFillQueue) : 0,
                  s_pcmFreeQueue ? (unsigned)uxQueueMessagesWaiting(s_pcmFreeQueue) : 0);
      lastUacBytes = uacBytes;
      lastMicBytes = micBytes;
      lastMicGateFrames = micGateFrames;
      lastDropped = dropped;
      lastUnderruns = underruns;
    }
#if ENABLE_MUSE_LMS
    // Alarm and idle voice playback are mutually exclusive in this task.
    static int32_t idle[512];
    if (MuseMix::tone.load() && s_audio && millis()-MuseMix::lastProgram.load()>55) {
      const auto rate=s_audio->museClock();
      if (rate && MuseMix::tone.load()) {
        MuseMix::bell(rate,idle,256);
        s_audio->museIdleWrite(idle,rate);
      }
      vTaskDelay(1);
      continue;
    }
    if (MuseHA::needsClock() && s_audio && millis()-MuseMix::lastProgram.load()>55) {
      // No ongoing program audio. Use the existing clock and DMA, never retune it.
      const auto rate=s_audio->museClock();
      const bool listening=MuseHA::capturing();
      // The next mic read can block for 10 ms. Queue 12.5 ms of the
      // ready tone first, in 256-frame writes. TTS keeps its usual cadence.
      const uint32_t target=listening ? rate/80 : 256;
      for (uint32_t n=0;rate && n<target;n+=256) {
        if (!MuseHA::render(rate,idle,256,true)) break;
        s_audio->museIdleWrite(idle,rate);
      }
      if (listening) pumpNetworkMic();
      vTaskDelay(1);
      continue;
    }
    if (MuseRoom::running() && s_audio && millis()-MuseMix::lastProgram.load()>180) {
      const auto rate=s_audio->museClock();
      if (MuseRoom::render(rate,idle,256,true)) s_audio->museIdleWrite(idle,rate);
    }
    if (MuseRoom::running() || MuseDuplex::control.accepts(MuseDuplex::Mode::Mic) || MuseHA::wantsSamples()) {
      pumpNetworkMic();
      vTaskDelay(1);
      continue;
    }
#endif
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}
} // namespace
#if ENABLE_MUSE_LMS
uint32_t usbMicSignalBlocks() { return micSignalBlocks.load(std::memory_order_relaxed); }
bool usbMicInUse() {
  const uint32_t polled = lastMicPoll.load();
  return polled && uint32_t(millis() - polled) < 200;
}
#endif

void usbAudioStartUsbDebugOnly()
{
#if ENABLE_USB_DEBUG_CDC
  uac_device_config_t config = {};
  const esp_err_t err = uac_device_init(&config);
  if (err != ESP_OK) {
    debugPrintf("[usb-audio] early usb debug init failed err=%d\n", (int)err);
  } else {
    debugPrintf("[usb-audio] early usb debug stack ready\n");
  }
#endif
}

void usbAudioBegin(Audio& audio, UsbAudioEventHandler handler)
{
  if (s_started.exchange(true)) {
    debugPrintf("[usb-audio] begin ignored: already started\n");
    return;
  }

  s_audio = &audio;
  s_handler = handler;
  buildDeviceName();

  if (!startEventTask()) {
    s_started = false;
    return;
  }

  if (!startPcmOutputTask()) {
    s_started = false;
    return;
  }

  if (!s_monitorTask) {
    const BaseType_t rc = xTaskCreatePinnedToCore(monitorTask, "usb_audio_mon",
#if ENABLE_MUSE_LMS
                                                  6656,
#else
                                                  4096,
#endif
                                                  nullptr, MONITOR_TASK_PRIORITY,
                                                  &s_monitorTask, MONITOR_TASK_CORE);
    if (rc != pdPASS) {
      debugPrintf("[usb-audio] monitor task create failed rc=%ld\n", (long)rc);
      s_monitorTask = nullptr;
      s_started = false;
      return;
    }
  }

  uac_device_config_t config = {};
  config.output_cb = uacOutputCb;
  config.input_cb = ENABLE_USB_MIC ? uacInputCb : nullptr;
  config.set_mute_cb = uacSetMuteCb;
  config.set_volume_cb = uacSetVolumeCb;
  config.cb_ctx = nullptr;

  const esp_err_t err = uac_device_init(&config);
  if (err != ESP_OK) {
    debugPrintf("[usb-audio] uac_device_init failed err=%d\n", (int)err);
    s_started = false;
    return;
  }

  debugPrintf("[usb-audio] ready device=%s rate=%u speaker_channels=%u mic_channels=%u\n",
              s_deviceName.c_str(), (unsigned)SAMPLE_RATE, (unsigned)CHANNELS,
              ENABLE_USB_MIC ? (unsigned)CHANNELS : 0U);
  emit(UsbAudioEvent::Ready, 0, s_deviceName.c_str());
}

bool usbAudioTakeSignal() { return s_usbSignal.exchange(false); }

bool usbAudioActive()
{
  return s_active.load();
}

uint32_t usbAudioBufferedMs()
{
  return bufferedMsFromBytes(s_bufferedBytes.load());
}

uint32_t usbAudioUnderruns()
{
  return s_underrunCount.load();
}

bool usbAudioBufferHealthy()
{
  return !s_active.load() || !audioModeAllows(AudioMode::UsbAudio) || usbAudioBufferedMs() >= PCM_DISPLAY_SAFE_BUFFER_MS;
}

const char* usbAudioDeviceName()
{
  buildDeviceName();
  return s_deviceName.c_str();
}

void usbAudioSetLocalVolume(uint8_t volume, uint8_t maxVolume)
{
  if (maxVolume == 0) return;
  uint32_t percent = ((uint32_t)volume * 100UL + (maxVolume / 2)) / maxVolume;
  if (percent > 100) percent = 100;
  s_hostVolume = percent;
  const esp_err_t err = uac_device_set_volume_percent(percent);
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    debugPrintf("[usb-audio] local volume sync failed err=%d\n", (int)err);
  }
}

void usbAudioSilence(bool silent)
{
  s_silenced.store(silent, std::memory_order_relaxed);
}

void usbAudioSetLocalMute(bool muted)
{
  const esp_err_t err = uac_device_set_mute_state(muted);
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    debugPrintf("[usb-audio] local mute sync failed err=%d\n", (int)err);
  }
}

void usbAudioSendHostVolumeDelta(int8_t steps)
{
  if (steps == 0) return;
  const uint16_t usage = steps > 0 ? HID_USAGE_CONSUMER_VOLUME_INCREMENT
                                   : HID_USAGE_CONSUMER_VOLUME_DECREMENT;
  uint8_t count = (uint8_t)abs((int)steps);
  if (count > 16) count = 16;
  while (count--) {
    const esp_err_t err = uac_device_send_hid_consumer_control(usage);
    if (err == ESP_ERR_NOT_SUPPORTED) return;
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE && err != ESP_ERR_TIMEOUT) {
      debugPrintf("[usb-audio] HID volume sync failed err=%d\n", (int)err);
      break;
    }
    vTaskDelay(8 / portTICK_PERIOD_MS);
  }
}

void usbAudioSendHostMuteToggle()
{
  const esp_err_t err = uac_device_send_hid_consumer_control(HID_USAGE_CONSUMER_MUTE);
  if (err != ESP_OK && err != ESP_ERR_NOT_SUPPORTED && err != ESP_ERR_INVALID_STATE && err != ESP_ERR_TIMEOUT) {
    debugPrintf("[usb-audio] HID mute sync failed err=%d\n", (int)err);
  }
}

void usbAudioSetMicNoiseGate(bool enabled)
{
  s_micNoiseGateEnabled = enabled;
  debugPrintf("[usb-audio] mic noise gate=%s open=%u close=%u\n",
              enabled ? "on" : "off",
              (unsigned)s_micNoiseGateOpenThreshold.load(),
              (unsigned)s_micNoiseGateCloseThreshold.load());
}

void usbAudioSetMicNoiseGateThresholds(uint16_t openThreshold, uint16_t closeThreshold)
{
  if (openThreshold < 50) openThreshold = 50;
  if (closeThreshold >= openThreshold) closeThreshold = openThreshold / 2;
  s_micNoiseGateOpenThreshold = openThreshold;
  s_micNoiseGateCloseThreshold = closeThreshold;
  debugPrintf("[usb-audio] mic noise gate thresholds open=%u close=%u enabled=%s\n",
              (unsigned)openThreshold,
              (unsigned)closeThreshold,
              s_micNoiseGateEnabled.load() ? "yes" : "no");
}

bool usbAudioMicNoiseGateEnabled()
{
  return s_micNoiseGateEnabled.load();
}

#else

namespace {
String s_deviceName;
}

void usbAudioBegin(Audio&, UsbAudioEventHandler) {}

void usbAudioStartUsbDebugOnly() {}
#if ENABLE_MUSE_LMS
bool usbMicInUse() { return false; }
#endif

bool usbAudioTakeSignal() { return false; }

bool usbAudioActive()
{
  return false;
}

uint32_t usbAudioBufferedMs()
{
  return 0;
}

uint32_t usbAudioUnderruns()
{
  return 0;
}

bool usbAudioBufferHealthy()
{
  return true;
}

const char* usbAudioDeviceName()
{
  if (s_deviceName.length() == 0) {
    const uint32_t suffix = (uint32_t)(ESP.getEfuseMac() & 0xFFFF);
    char name[24];
    snprintf(name, sizeof(name), "Muse Radio-%04X", (unsigned)suffix);
    s_deviceName = name;
  }
  return s_deviceName.c_str();
}

void usbAudioSetLocalVolume(uint8_t, uint8_t) {}

void usbAudioSetLocalMute(bool) {}

void usbAudioSilence(bool) {}

void usbAudioSendHostVolumeDelta(int8_t) {}

void usbAudioSendHostMuteToggle() {}

void usbAudioSetMicNoiseGate(bool) {}

void usbAudioSetMicNoiseGateThresholds(uint16_t, uint16_t) {}

bool usbAudioMicNoiseGateEnabled()
{
  return false;
}

#endif
