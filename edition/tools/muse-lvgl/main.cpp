// Local instrument. Nothing here opens a network, serial port or hardware device.
#include "display.h"
#include "machine.h"
#include "views.h"

using namespace lab;
static State s;
static lv_display_t *disp;
static uint16_t screen[240][320];  // browser only, normally a push to SPI
alignas(4) static uint8_t tiles[320*24*2];
static unsigned dirty, peak;
static int phase;
static void flush(lv_display_t* d,const lv_area_t* a,uint8_t* src) {
  const size_t n=a->x2-a->x1+1;
  for(int y=a->y1;y<=a->y2;y++){
    memcpy(&screen[y][a->x1],src,n*2);
    src+=n*2;dirty+=n;
  }
  lv_display_flush_ready(d);
}
static void draw(lv_event_t *e){
  Views ui{ {lv_event_get_layer(e),phase}, s };
  ui.paint();
}
extern "C" {
uint16_t* init_demo(){
  lv_init();s.init();
  disp=lv_display_create(320,240);
  lv_display_set_color_format(disp,LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(disp,flush);
  lv_display_set_buffers(disp,tiles,nullptr,sizeof tiles,LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_obj_t* obj=lv_screen_active();
  lv_obj_remove_style_all(obj);
  lv_obj_set_scrollable(obj,false);
  lv_obj_set_style_bg_color(obj,lv_color_hex(display::bg),0);
  lv_obj_set_style_bg_opa(obj,LV_OPA_COVER,0);
  lv_obj_add_event_cb(obj,draw,LV_EVENT_DRAW_MAIN,nullptr);
  return &screen[0][0];
}
uint16_t* artbuffer(int i){return assets[i?1:0];}
int show(int id){s.choose(Page(id));return s.page;}
int key(int k){s.input(k);return s.page;}
int page(){return s.page;}
int metric(int i){
  lv_mem_monitor_t m{};lv_mem_monitor(&m);
  return i==0?m.max_used:i==1?dirty:i==2?s.volume:i==3?s.muted:i==4?s.model.tour.page:
         i==5?int(s.wifi.page):i==6?s.rows.selected:i==7?int(s.model.multi.page):int(s.model.room.open);
}
void paint(int frame){
  dirty=0;phase=frame;
  lv_tick_inc(100);
  if(s.page==Menu)s.model.snapshot(s.rows);
  lv_area_t area{0,0,319,239};
  if(frame>0 && s.page<=NoArt) area={8,119,150,194};
  lv_obj_invalidate_area(lv_screen_active(),&area);
  lv_refr_now(disp);
}
}
