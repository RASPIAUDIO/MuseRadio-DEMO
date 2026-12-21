// PNG and progressive JPEG support for Muse Radio, separate from the
// ROM baseline JPEG decoder. No filesystem, SIMD or floating-point HDR.
#if ENABLE_MUSE_LMS
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"
#include <mutex>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_heap_caps.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_FAILURE_STRINGS
#define STBI_MAX_DIMENSIONS 1024
#define STBI_MALLOC(n) ((n) <= 2097152 ? heap_caps_malloc((n), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : NULL)
#define STBI_REALLOC(p,n) ((n) <= 2097152 ? heap_caps_realloc((p), (n), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : NULL)
#define STBI_FREE(p) free(p)
#include "../third_party/stb/stb_image.h"

static bool decodePicture(const uint8_t* src, size_t length, uint16_t* out, unsigned side, bool startup) {
  if (!src || !out || !side || length < 16 || length > 128*1024) return false;
  int w=0,h=0,channels=0;
  if (!stbi_info_from_memory(src, length, &w, &h, &channels) ||
      (startup && (w!=320 || h!=240 || channels!=3)) ||
      w < 1 || h < 1 || w > 1024 || h > 1024 || w*h > 512*512 ||
      heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < 384*1024u + (unsigned)(w*h)*9) return false;
  auto* rgba=stbi_load_from_memory(src,length,&w,&h,&channels,4);
  if (!rgba) return false;
  if (startup && (w!=320 || h!=240 || channels!=3)) { stbi_image_free(rgba); return false; }
  unsigned largest = w > h ? w : h;
  unsigned destW = ((unsigned)w * side + largest-1) / largest;
  unsigned destH = ((unsigned)h * side + largest-1) / largest;
  if (!startup) memset(out,0,side*side*sizeof(*out));
  for (unsigned y=0;y<destH;++y) for (unsigned x=0;x<destW;++x) {
    auto* p=rgba+4*((y*h/destH)*w+x*w/destW);
    unsigned alpha=p[3];
    uint16_t rgb=((p[0]*alpha/255u >> 3) << 11) | ((p[1]*alpha/255u >> 2) << 5) | (p[2]*alpha/255u >> 3);
    out[((startup ? 0 : (side-destH)/2)+y)*side+(side-destW)/2+x]=(rgb>>8)|(rgb<<8);
  }
  stbi_image_free(rgba);
  return true;
}

// The RTSP and Sendspin callbacks have small stacks. In particular PNG
// inflate tables cannot safely share them. Serialize on a dedicated stack.
// The caller retains the input until done, so no extra frame copy is needed.
namespace {
struct DecodeJob {
  const uint8_t* src;
  size_t size;
  uint16_t* out;
  unsigned side;
  bool startup;
  bool success;
};
static QueueHandle_t jobs;
static SemaphoreHandle_t done;
static TaskHandle_t decoder;
static std::mutex decodeLock;
static void pictureTask(void*) {
  for (;;) {
    DecodeJob* job=nullptr;
    if (xQueueReceive(jobs,&job,portMAX_DELAY)==pdTRUE) {
      job->success=decodePicture(job->src,job->size,job->out,job->side,job->startup);
      xSemaphoreGive(done);
    }
  }
}
}
static bool submitPicture(const uint8_t* src, size_t length, uint16_t* out, unsigned side, bool startup) {
  std::lock_guard<std::mutex> lock(decodeLock);
  if (!decoder) {
    if (!jobs) jobs=xQueueCreate(1,sizeof(DecodeJob*));
    if (!done) done=xSemaphoreCreateBinary();
    if (!jobs || !done) return false;
    if (xTaskCreatePinnedToCoreWithCaps(pictureTask,"cover",32768,nullptr,1,&decoder,0,
          MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS) return false;
  }
  DecodeJob job{src,length,out,side,startup,false};
  DecodeJob* ptr=&job;
  if (xQueueSend(jobs,&ptr,0)!=pdTRUE) return false;
  xSemaphoreTake(done,portMAX_DELAY);
  return job.success;
}

bool museDecodePicture(const uint8_t* src, size_t length, uint16_t* out, unsigned side) {
  return submitPicture(src,length,out,side,false);
}

bool museDecodeStartup(const uint8_t* src, size_t length, uint16_t* out) {
  return submitPicture(src,length,out,320,true);
}
#endif
