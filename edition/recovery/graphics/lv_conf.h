#pragma once
#include "../../tools/muse-lvgl/lv_conf.h"
// The UI has one owner at a time. Reserve its arena in PSRAM, never in DMA RAM.
#ifdef __cplusplus
extern "C"
#endif
void *muse_lv_arena(void);
#define LV_MEM_POOL_ALLOC(size) muse_lv_arena()
#define LV_USE_IMAGE 0
#define LV_USE_CANVAS 0
#define LV_USE_SCALE 0
#define LV_USE_ARC 0
#define LV_USE_SLIDER 0
#define LV_USE_BUTTON 0
#define LV_USE_BAR 0
#define LV_USE_CHECKBOX 0
#define LV_USE_SWITCH 0
#define LV_USE_SPINNER 0
#define LV_USE_TABLE 0
#define LV_USE_LINE 0
#define LV_USE_CHART 0
#define LV_USE_ARCLABEL 0
#define LV_USE_LED 0
#define LV_USE_LABEL 0
#undef LV_USE_QRCODE
#define LV_USE_QRCODE 0
#define LV_USE_IMAGEBUTTON 0
#define LV_USE_ANIMIMG 0
#define LV_USE_VECTOR_GRAPHIC 0
#define LV_DRAW_SW_SUPPORT_ARGB8888 0
