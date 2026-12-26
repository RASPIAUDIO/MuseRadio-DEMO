#pragma once
// Bench build only. Map two pages entirely beyond the 4 MiB direct window.
#include <esp_flash.h>
#include <esp_heap_caps.h>
#include <esp_psram.h>
#include <esp32/himem.h>
#include <cJSON.h>

namespace MemoryProbe {
constexpr size_t page = ESP_HIMEM_BLKSZ;
constexpr size_t direct = 4 * 1024 * 1024;
static_assert(CONFIG_SPIRAM_BANKSWITCH_RESERVE == 1);
#if CONFIG_SPIRAM_2T_MODE
#error "The PSRAM size probe requires 2T mode disabled"
#endif
static uint32_t flashBytes;
static size_t chipBytes;
static const char* result = "not-run";

static const char* verify() {
  if (chipBytes <= direct) return "no-extra-pages";
  if (chipBytes != 2 * direct || esp_himem_reserved_area_size() != page ||
      esp_himem_get_phys_size() != chipBytes - direct + page)
    return "unexpected-layout";
  const size_t freeBefore = esp_himem_get_free_size();
  if (freeBefore != esp_himem_get_phys_size()) return "pool-in-use";
  // Own the pool temporarily at startup. The first page aliases the
  // reserved window. Test the final two physical pages, never heap memory.
  esp_himem_handle_t memory{};
  esp_himem_rangehandle_t window{};
  if (esp_himem_alloc(freeBefore, &memory) != ESP_OK) return "alloc-failed";
  if (esp_himem_alloc_map_range(page, &window) != ESP_OK) {
    esp_himem_free(memory);
    return "range-failed";
  }
  const char* status = "verified";
  for (unsigned pass=0; pass<4; ++pass) {
    const unsigned bank = pass & 1;
    void* ptr = nullptr;
    if (esp_himem_map(memory, window, freeBefore - (2-bank)*page, 0, page, 0, &ptr) != ESP_OK) {
      status = "map-failed";
      break;
    }
    auto* words = static_cast<volatile uint32_t*>(ptr);
    bool ok = true;
    for (size_t i=0; i<page/sizeof(uint32_t); ++i) {
      const uint32_t value = (bank ? 0x55AAFF00u : 0xAA5500FFu) ^ uint32_t(i);
      if (pass<2) words[i] = value;
      else if (words[i] != value) { ok=false; break; }
    }
    if (esp_himem_unmap(window, ptr, page) != ESP_OK) return "unmap-failed";
    if (!ok) { status = "pattern-failed"; break; }
  }
  const auto releaseWindow = esp_himem_free_map_range(window);
  const auto releaseMemory = esp_himem_free(memory);
  if (releaseWindow != ESP_OK || releaseMemory != ESP_OK || esp_himem_get_free_size()!=freeBefore)
    return "release-failed";
  return status;
}

static void begin() {
  chipBytes = esp_psram_get_size();
  if (esp_flash_get_physical_size(nullptr, &flashBytes) != ESP_OK) flashBytes=0;
  result = verify();
  Serial.printf("[mn-memory] flash=%u psram=%u high=%s\n", unsigned(flashBytes),
                unsigned(chipBytes), result);
}

static void report(cJSON* root) {
  auto* obj = cJSON_AddObjectToObject(root, "memory_probe");
  if (!obj) return;
  cJSON_AddNumberToObject(obj, "flash_physical", flashBytes);
  cJSON_AddNumberToObject(obj, "psram_physical", chipBytes);
  cJSON_AddNumberToObject(obj, "reserved_window", esp_himem_reserved_area_size());
  cJSON_AddNumberToObject(obj, "himem_free", esp_himem_get_free_size());
  cJSON_AddStringToObject(obj, "high_pages", result);
  auto pool=[&](const char* name, uint32_t caps) {
    multi_heap_info_t s{};
    heap_caps_get_info(&s,caps);
    auto* p=cJSON_AddObjectToObject(obj,name);
    if (!p) return;
    cJSON_AddNumberToObject(p,"total",heap_caps_get_total_size(caps));
    cJSON_AddNumberToObject(p,"free",s.total_free_bytes);
    cJSON_AddNumberToObject(p,"largest",s.largest_free_block);
    cJSON_AddNumberToObject(p,"low_water",s.minimum_free_bytes);
  };
  pool("psram_heap", MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  pool("internal", MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  pool("dma", MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA|MALLOC_CAP_8BIT);
}
}
