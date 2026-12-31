// Muse Radio B62. LVGL owns drawing and clipping. The existing ST7789 driver
// only transports RGB565 tiles and the decoder's already byte-swapped album art.
#include "MuseDraw.h"
#include "MusePanel.h"
#include "PlaybackDisplay.h"
#include "UiTheme.h"
#include "MuseMicIcon.h"
#include "MuseTourView.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include <freertos/semphr.h>
#include <qrcodeR.h>

namespace MusePanel {
using namespace display;
namespace {
TFT_eSPI *bus;
lv_display_t *out;
void *arena;
SemaphoreHandle_t lock;
using Painter=void (*)(void *,Draw &);
using Composite=void (*)(void *,const lv_area_t &,uint16_t *);
Composite composite;
Painter callback;
void* context;
// Set by the OTA painter and consumed by the synchronous flush under lock.
bool *promptSent;
bool promptVisible;
unsigned peakUse, stack;
unsigned frameCounter, drawingUs, slowestUs, missed;
unsigned fftCounter, spectrumCounter;
void onDraw(lv_event_t *event) {
  Draw d{lv_event_get_layer(event),0};
  if(callback)callback(context,d);
}
void send(lv_display_t *screen,const lv_area_t *a,uint8_t *pixels) {
  if(composite)composite(context,*a,reinterpret_cast<uint16_t*>(pixels));
  // The entire 22-row prompt fits in a single 24-row strip. Reject partial
  // transfers and revoke the prompt when another owner replaces its footer.
  const bool prompt=promptSent && a->x1==0 && a->x2==319 && a->y1<=218 && a->y2==239;
  if(a->y2>=218 && !prompt)__atomic_store_n(&promptVisible,false,__ATOMIC_RELEASE);
  bus->pushImage(a->x1,a->y1,a->x2-a->x1+1,a->y2-a->y1+1,reinterpret_cast<uint16_t*>(pixels));
  lv_display_flush_ready(screen);
  if(prompt){
    *promptSent=true;
    __atomic_store_n(&promptVisible,true,__ATOMIC_RELEASE);
  }
}
Color rgb(uint16_t c){return (c&0xf800)<<8|(c&0x07e0)<<5|(c&31)<<3;}
Color accent(){return uiTheme()==0?aqua:rgb(uiAccent());}
}
extern "C" void* muse_lv_arena(){return arena;}
unsigned peak(){return __atomic_load_n(&peakUse,__ATOMIC_RELAXED);}
unsigned stackFree(){return __atomic_load_n(&stack,__ATOMIC_RELAXED);}
unsigned frames(){return __atomic_load_n(&frameCounter,__ATOMIC_RELAXED);}
unsigned fftFrames(){return __atomic_load_n(&fftCounter,__ATOMIC_RELAXED);}
unsigned spectrumFrames(){return __atomic_load_n(&spectrumCounter,__ATOMIC_RELAXED);}
void sampled(){__atomic_add_fetch(&fftCounter,1,__ATOMIC_RELAXED);}
unsigned busyUs(){return __atomic_load_n(&drawingUs,__ATOMIC_RELAXED);}
unsigned maxUs(){return __atomic_load_n(&slowestUs,__ATOMIC_RELAXED);}
unsigned misses(){return __atomic_load_n(&missed,__ATOMIC_RELAXED);}
bool updateVisible(){return __atomic_load_n(&promptVisible,__ATOMIC_ACQUIRE);}
bool begin(TFT_eSPI& lcd){
  if(out)return true;
  constexpr size_t strip=320*24*2;
  auto *buffer=heap_caps_malloc(strip,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  arena=heap_caps_malloc(LV_MEM_SIZE,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  lock=xSemaphoreCreateMutex();
  if(!arena||!buffer||!lock){
    free(arena);free(buffer);arena=nullptr;if(lock)vSemaphoreDelete(lock);lock=nullptr;
    return false;
  }
  bus=&lcd;
  lv_init();
  out=lv_display_create(320,240);
  if(!out)return false;
  lv_display_set_color_format(out,LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(out,send);
  lv_display_set_buffers(out,buffer,nullptr,strip,LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_obj_t *screen=lv_screen_active();
  lv_obj_remove_style_all(screen);
  lv_obj_set_scrollable(screen,false);
  lv_obj_set_style_bg_color(screen,lv_color_hex(bg),0);
  lv_obj_set_style_bg_opa(screen,LV_OPA_COVER,0);
  lv_obj_add_event_cb(screen,onDraw,LV_EVENT_DRAW_MAIN,nullptr);
  // Drain LVGL's initial full-screen invalidation before any custom startup image.
  const bool swapped=bus->getSwapBytes();bus->setSwapBytes(true);
  lv_refr_now(out);bus->setSwapBytes(swapped);
  return true;
}
namespace {
bool render(lv_area_t area,Painter fn,void *ctx,Composite blend=nullptr) {
  if(!out || xSemaphoreTake(lock,pdMS_TO_TICKS(350))!=pdTRUE){
    __atomic_add_fetch(&missed,1,__ATOMIC_RELAXED);
    return false;
  }
  const auto started=esp_timer_get_time();
  context=ctx;callback=fn;composite=blend;
  const bool swapped=bus->getSwapBytes();
  bus->setSwapBytes(true);
  lv_tick_inc(20);
  lv_obj_invalidate_area(lv_screen_active(),&area);
  lv_refr_now(out); // synchronous, references to caller-owned data expire here
  callback=nullptr;context=nullptr;composite=nullptr;promptSent=nullptr;
  bus->setSwapBytes(swapped);
  // Both APIs scan memory for a historical watermark. Sampling on every
  // bar transfer needlessly walks PSRAM while the decoder is running.
  static unsigned barChecks;
  if(!blend || (++barChecks & 15U)==0){
    lv_mem_monitor_t mem{};lv_mem_monitor(&mem);
    __atomic_store_n(&peakUse,mem.max_used,__ATOMIC_RELAXED);
    unsigned freeNow=uxTaskGetStackHighWaterMark(nullptr);
    if(!stackFree()||freeNow<stackFree())__atomic_store_n(&stack,freeNow,__ATOMIC_RELAXED);
  }
  const unsigned spent=unsigned(esp_timer_get_time()-started);
  __atomic_add_fetch(&drawingUs,spent,__ATOMIC_RELAXED);
  if(spent>maxUs())__atomic_store_n(&slowestUs,spent,__ATOMIC_RELAXED);
  xSemaphoreGive(lock);
  return true;
}
template<class F> bool paint(int x,int y,int w,int h,F fn){
  return render({x,y,x+w-1,y+h-1},[](void *c,Draw& d){(*static_cast<F*>(c))(d);},&fn);
}
}
void logo(const char *version){
  paint(0,0,320,240,[&](Draw& d){
    d.wave(122,82,aqua,9,9,23,5);d.mid(160,131,"Muse Radio",22);
    d.mid(160,171,"RASPIAUDIO",12,muted);d.mid(160,207,version,12,aqua);
  });
}
void message(const char* title,const char* a,const char* b,bool warn) {
  paint(0,0,320,240,[&](Draw& d){
    Color c=warn?gold:aqua;
    d.head(title,c);d.wave(143,84,c,7,5,12,3);
    d.mid(160,123,a,18,paper,306);d.mid(160,160,b,12,muted,310);
  });
}
} // MusePanel

namespace MusePanel {
static void battery(Draw& d,int percent,bool usb){
  const Color c=percent>15||usb?muted:rose;
  d.box(281,6,23,12,c,3);d.box(282,7,21,10,bg,2);d.box(305,10,2,4,c,1);
  if(usb){
    d.stroke(294,7,290,12,aqua);d.stroke(290,12,295,12,aqua);d.stroke(295,12,291,16,aqua);
  } else d.box(284,9,17*std::clamp(percent,0,100)/100,6,c,1);
}
void bar(int bars,int level,bool usb,int mic,const char* src,int vol){
  paint(0,0,320,24,[&](Draw& d){
    const Color c=accent();
    if(bars==-2)d.txt(6,4,"4G",12,c);
    else{
      for(int i=1;i<=3;i++)d.arc(19,18,i*4+2,225,315,i<=bars?c:chip,2);
      d.dot(19,17,1,bars>=0?c:rose);
      if(bars<0)d.stroke(10,4,26,19,rose,2);
    }
    // Keep all six digits visible, including the widest combination, even
    // while a menu owns the body and the local microphone indicator is on.
    const char* pin=strstr(src,"PIN ");
    if(pin)d.txt(38,3,pin,15,gold,139);
    else d.txt(38,3,src,15,paper,139);
    if(mic==int(MuseMicIcon::State::Local)){
      d.arc(191,11,11,205,340,aqua,1);d.arc(191,11,11,25,160,aqua,1);
      d.stroke(201,7,198,6,aqua,1);d.stroke(181,15,184,16,aqua,1);
      d.box(189,5,5,8,aqua,2);d.arc(191,11,5,0,180,aqua,1);d.box(190,15,2,3,aqua);
    }else if(mic==int(MuseMicIcon::State::Outbound))d.mic(191,11,rose);
    d.speaker(227,11,vol?muted:rose,!vol);
    char n[8];snprintf(n,sizeof n,"%d",vol);d.end(265,4,n,12);
    battery(d,level,usb);d.box(11,23,298,1,line);
  });
}
void hints(const char* a,const char* b,const char* c,int selected){
  paint(0,218,320,22,[&](Draw& d){
    d.box(11,218,298,1,line);
    const char* labels[3]={a,b,c};
    for(int i=0;i<3;i++){
      const int x=11+100*i;bool on=i==selected;
      d.box(x,221,17,17,on?accent():chip,5);
      d.mid(x+8,222,i==0?"1":i==1?"2":"3",12,on?dark:paper);
      d.txt(x+22,222,labels[i],12,on?accent():muted,74);
    }
  });
}
void timer(const char* text,int progress,uint16_t ink,bool live){
  paint(0,218,320,22,[&](Draw& d){
    d.box(0,218,320,22,live?0x842632:card);
    d.mid(160,progress<0?221:219,text,12,paper,314);
    if(progress>=0)d.progress(6,235,308,std::clamp(progress/10,0,100),rgb(ink),4);
  });
}
void pin(const char* code){
  paint(0,24,320,194,[&](Draw& d){
    d.mid(160,40,"Sendspin pairing",18,accent());
    d.mid(160,75,"Enter in Music Assistant",15);
    d.mid(160,103,code,54,paper);
    d.mid(160,180,"Only if you requested pairing",12,muted);
  });
}
void notice(const char* mode,const char* status){
  paint(0,24,320,194,[&](Draw& d){
    d.mid(160,39,mode,18,accent());d.mid(160,66,status,12,muted);
    d.mid(160,106,"Switch OFF for 5 seconds",18,gold);
    d.mid(160,142,"Use the rear ON/OFF switch",15);
    d.mid(160,169,"Then turn it back on",15);
  });
}
void clock(const char *text,const char *date,const char *source){
  paint(0,0,320,240,[&](Draw& d){
    d.mid(160,35,date,15,muted);d.mid(160,79,text,54,paper);
    d.mid(160,174,source,15,accent());
  });
}
bool update(bool review,unsigned version,unsigned seconds,bool lit){
  bool sent=false;
  const bool rendered=paint(0,218,320,22,[&](Draw& d){
    char label[70];
    if(review)snprintf(label,sizeof label,"B%u  Lower: install   Upper: later   %us",version,seconds);
    else snprintf(label,sizeof label,"B%u  Lower: review   Upper: later",version);
    const auto c=review?gold:blue;
    d.box(0,218,320,22,c);d.txt(7,221,label,12,dark,283);
    d.dot(305,223,4,dark);d.dot(305,223,2,c);d.dot(305,234,4,dark);
    if(lit)d.chevron(295,233,dark);
    promptSent=&sent;
  });
  if(rendered && !sent)__atomic_add_fetch(&missed,1,__ATOMIC_RELAXED);
  return rendered && sent && updateVisible();
}
void guide(int step,int frame,bool full){
  const auto &v=MuseTour::cards[step];
  paint(full?0:10,full?24:80,full?320:118,full?194:111,[&](Draw& d){
    const Color c=step==5?gold:step==4?blue:accent();
    char pos[18];snprintf(pos,sizeof pos,"%d / 6",step+1);
    d.txt(13,31,"Button guide",15);d.end(306,32,pos,12,c);
    for(int j=0;j<6;++j)d.box(13+j*50,56,44,4,j<=step?c:chip,2);
    d.box(12,85,115,98,chip,13,card);d.box(21,95,65,46,dark,5);
    d.wave(31,118,c,9,5,11,3);
    auto dial=[&](int x,int y,int r,bool on){
      if(on)d.arc(x,y,r+4+(frame%2)*2,0,360,c,2);
      d.dot(x,y,r,on?c:faint);d.dot(x,y,r-3,on?dark:card);
    };
    dial(105,111,11,step==1);dial(105,157,11,!step||step>=4);
    if(step==5)d.arc(105,111,15,0,360,muted,1);
    for(int j=0;j<3;j++)dial(31+j*21,166,5,step==2&&frame%3==j);
    dial(52,151,5,step==3);d.tick(52,151,step==3?c:paper,1);
    d.dot(31,151,4,bg);d.dot(73,151,4,bg);
    d.txt(139,82,v.title,width(v.title,18)>175?15:18,c,175);
    d.txt(139,115,v.one,width(v.one,15)>175?12:15,paper,175);
    d.txt(139,137,v.two,15,paper,175);d.txt(139,159,v.three,15,muted,175);
    d.mid(160,194,step==5?"Press lower dial to finish":"Press lower dial for next tip",12,c);
  });
}
void station(const char* const names[],int pos,int count){
  paint(0,24,320,194,[&](Draw& d){
    char t[24];snprintf(t,sizeof t,"%d / %d",pos+1,count);
    d.txt(14,32,"Stations",15);d.end(306,33,t,12,accent());
    for(int j=0;j<5;j++){
      int y=55+32*j;
      if(j==2)d.box(9,y,302,31,mix(bg,accent(),43),8);
      d.mid(160,y+5,names[j],j==2?18:15,j==2?accent():j==0||j==4?faint:paper,284);
    }
  });
}
} // MusePanel

namespace MusePanel {
void portal(const char *ap,const char *pass,const char* warning,bool back,int percent,bool usb,const char *payload,unsigned frame){
  if(frame){
    paint(278,172,26,26,[&](Draw& d){
      d.arc(291,185,frame%2?10:12,0,360,aqua,2);d.dot(291,185,4,aqua);
    });
    return;
  }
  QRCode code;
  uint8_t bits[qrcode_getBufferSize(4)];
  qrcode_initText(&code,bits,4,0,payload);
  paint(0,0,320,240,[&](Draw& d){
    d.head("Wi-Fi setup",aqua," ");battery(d,percent,usb);
    // 33 modules, integer pixels, quiet zone 4 modules on all four sides.
    d.box(10,48,123,123,0xffffff,6);
    for(int y=0;y<code.size;y++)for(int x=0;x<code.size;x++)
      if(qrcode_getModule(&code,x,y))d.box(22+3*x,60+3*y,3,3,0);
    d.txt(144,48,"Scan to join",18);d.txt(144,81,ap,15,aqua,172);
    d.txt(144,106,"Password",12,muted);d.txt(144,123,pass,15);
    d.txt(144,152,"192.168.4.1",12,muted);
    d.txt(13,177,"Lower dial for manual setup",15,paper,260);
    d.arc(291,185,10,0,360,aqua);d.dot(291,185,4,aqua);
    d.hint(warning&&*warning?warning:back?"USB setup available   /   Returns in 60 s":"Or use USB setup on your computer",warning&&*warning?gold:muted);
  });
}
void manual(const MuseWifi::Setup& w,bool reveal){
  using P=MuseWifi::Page;
  paint(0,0,320,240,[&](Draw& d){
    if(w.page==P::List){
      d.head("Choose Wi-Fi",aqua," ");
      const int top=std::min(std::max(0,w.selected-2),std::max(0,w.count-4));
      for(int i=top;i<=w.count&&i<top+5;++i){
        bool on=i==w.selected;int y=42+(i-top)*32;
        if(on)d.box(12,y,296,30,0x133E39,8);
        if(i<w.count)d.wifi(33,y+17,on?aqua:muted);else d.txt(27,y+4,"+",18,muted);
        d.txt(55,y+5,i==w.count?"Hidden network":w.networks[i].name,15,on?aqua:paper,225);
        d.chevron(290,y+15,on?aqua:muted);
      }
      d.foot("Back","Rescan","Hidden");
    }else if(w.page==P::Name||w.page==P::Password){
      const bool name=w.page==P::Name;
      d.head(name?"Network name":"Password",aqua,w.ssid);
      char buf[66];memset(buf,'*',sizeof buf);buf[strlen(w.password)]=0;
      d.box(13,50,294,36,card,7);
      const char* text=name?w.ssid:reveal?w.password:buf;
      while(width(text,15)>245)++text;
      d.txt(24,58,w.open?"Open network":text,15);
      if(!w.open)d.box(26+width(text,15),57,2,21,aqua);
      for(int i=-4;i<=4&&!w.open;++i){
        int x=160+33*i;char z[]={w.keys[(w.cursor+i+w.keyCount)%w.keyCount],0};
        if(!i)d.box(x-15,103,30,39,aqua,7);
        d.mid(x,109,z[0]==' '?"_":z,22,!i?dark:std::abs(i)<3?paper:faint);
      }
      d.mid(160,153,w.message?w.message:w.open?"No password required":"Press the lower dial to add",15,w.message?rose:muted);
      d.mid(160,179,name?"CHECK to continue":w.open?"CHECK to connect":"Hold VOL to show   /   CHECK to join",12,aqua);
      d.foot("Back","Delete","ABC");
    }else{
      d.head("Wi-Fi",aqua," ");d.dot(160,87,27,chip);d.wifi(160,87,aqua);
      d.mid(160,130,w.page==P::Scanning?"Scanning...":w.page==P::Joining?"Connecting...":"Connected",22);
      d.mid(160,164,w.ssid,15,aqua);
      d.hint(w.page==P::Saved?"Settings saved":"1   Back");
    }
  });
}
} // MusePanel

namespace MusePanel {
static int firstRow(const ListView &v){
  return std::min(std::max(0,v.selected-2),std::max(0,v.rows-5));
}
static void icon(Draw& d,int n,int x,int y,Color c) {
  switch(n){
    case 0:d.wifi(x,y+1,c);break;
    case 1:d.box(x-9,y-7,18,13,c,3);d.box(x-7,y-5,14,9,card,2);d.box(x-5,y+7,10,2,c);break;
    case 2:d.wave(x-8,y,c,5,4,7,2);break;
    case 3:d.arc(x,y,9,0,360,c,2);d.dot(x+3,y-3,6,card);break;
    case 4:d.bars(x-7,y,c);break;
    case 5:d.mic(x,y,c);break;
    case 6:d.arc(x,y,8,0,360,c);d.dot(x,y,3,c);break;
    case 7:d.arc(x,y,10,0,360,c);d.box(x-1,y,2,5,c);d.dot(x,y-4,1,c);break;
    case 8:d.clock(x,y,c);break;
    case 9:d.stroke(x-6,y+1,x+1,y-9,c);d.stroke(x-6,y+1,x+5,y-1,c);d.stroke(x+5,y-1,x-1,y+9,c);break;
    case 10:for(int a=-1;a<=1;a+=2){d.box(x+a*6-4,y-8,9,17,c,2);d.dot(x+a*6,y+3,3,card);d.dot(x+a*6,y-4,1,card);}break;
    default:d.tick(x,y,c);
  }
}
static void row(Draw& d, const ListView& v,int j,int shift){
  bool home=!strcmp(v.title,"Settings");
  const auto& r=v.row[j];int y=57+(j-firstRow(v))*32;
  bool on=j==v.selected;
  Color c=r.editing?gold:accent();
  Color base=on?mix(bg,c,42):bg;
  if(on){d.box(8,y,300,30,base,8);d.box(8,y+6,3,18,c,2);}
  int x=home?47:18;
  if(home)icon(d,v.listTop+j,27,y+15,on?c:muted);
  int room=294-x;
  if(r.value[0]){
    const int vw=std::min(134,width(r.value,12)+14);
    if(r.editing)d.box(296-vw,y+4,vw,22,gold,6);
    d.end(289,y+7,r.value,12,r.editing?dark:on?c:muted,vw-10);
    room-=vw+4;
  }else if(r.folder||r.action){d.chevron(284,y+15,on?c:faint);room-=17;}
  d.txt(x-shift,y+6,r.name,15,on?c:paper,shift?1100:room);
}
static void list(const ListView &v){
  const int start=firstRow(v);
  paint(0,24,320,194,[&](Draw&d){
    const int n=v.listSize?v.listSize:v.rows;
    const auto c=accent();
    char pos[18]="";
    if(v.selected>=0)snprintf(pos,sizeof pos,"%d / %d",v.listTop+v.selected+1,n);
    const char* title=strstr(v.title,"Settings > ")==v.title?v.title+11:v.title;
    d.txt(13,30,v.band>=0?"Equalizer":title,15,paper,201);
    d.end(305,32,v.position[0]?v.position:pos,12,c,90);
    if(v.message[0]){d.mid(160,105,v.message,15);d.mid(160,133,v.detail,12,muted);return;}
    if(v.band>=0&&v.selected>=0){
      const auto &r=v.row[v.selected];
      Color active=r.editing?gold:c;
      d.txt(18,59,r.name,18);d.end(301,59,r.value,18,active);
      const char* freq[]={"31","62","125","250","500","1k","2k","4k","8k","16k"};
      for(int j=0;j<10;j++){
        int x=28+29*j,y=137-3*v.equalizer[j];
        if(v.band==j)d.box(x-13,90,27,120,mix(bg,active,42),7);
        d.box(x-1,98,3,78,chip,2);d.box(x-6,136,13,2,faint);
        d.box(x-1,std::min(137,y),3,std::abs(137-y)+1,v.band==j?active:muted,1);
        d.box(x-7,y-4,15,9,v.band==j?active:muted,3);
        d.mid(x,186,freq[j],12,v.band==j?active:muted);
      }
    }else if(v.selected<0&&v.rows>5){
      for(int j=0;j<v.rows;j++){int y=54+23*j;d.txt(14,y,v.row[j].name,15,muted,134);d.end(303,y,v.row[j].value,15,paper,150);}
    }else{
      for(int j=start;j<std::min(v.rows,start+5);++j)row(d,v,j,0);
      if(n>5&&v.selected>=0){
        int h=std::max(10,155*5/n);
        d.box(312,59,3,155,chip,2);d.box(312,59+(155-h)*std::min(n-5,v.listTop+start)/(n-5),3,h,c,2);
      }
    }
  });
}
static int scroll(int excess,uint32_t elapsed){
  if(excess<=0)return 0;
  const int steps=excess+48;
  return std::clamp(int((elapsed/40)%steps)-22,0,excess);
}
static void marquee(const ListView& v,uint32_t elapsed){
  static int last=-1;
  if(v.selected<0||v.selected>=v.rows)return;
  auto &r=v.row[v.selected];
  const int room=276-(r.value[0]?std::min(134,width(r.value,12)+14)+4:r.folder||r.action?17:0);
  int shift=scroll(width(r.name,15)-room,elapsed);
  if(last==shift)return;
  last=shift;
  paint(18,57+32*(v.selected-firstRow(v))+4,room,22,[&](Draw& d){row(d,v,v.selected,shift);});
}
}
void drawListView(TFT_eSPI&,const ListView&v,const ListView*){MusePanel::list(v);}
void drawListMarquee(TFT_eSPI&,const ListView&v,uint32_t elapsed){MusePanel::marquee(v,elapsed);}

#if ENABLE_MUSE_LMS
#include "lms_budget.h"
#endif
namespace MusePanel {
static void diagnostics(const PlaybackDisplayData& p){
  multi_heap_info_t h{};
  heap_caps_get_info(&h,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  char lines[8][72];
  snprintf(lines[0],72,"%s   /   %s",playbackSourceLabel(p.mode),p.codec?p.codec:"--");
  snprintf(lines[1],72,"In %u Hz   /   I2S %u Hz",unsigned(p.output.inputRate),unsigned(p.output.outputRate));
  snprintf(lines[2],72,"%s   /   Short writes %u",p.sync?p.sync:"--",unsigned(p.output.shortWrites));
  snprintf(lines[3],72,"%s   %u",p.bufferLabel?p.bufferLabel:"Buffer events",unsigned(p.bufferEvents));
  snprintf(lines[4],72,"Internal %u KiB   /   Min %u KiB",unsigned(h.total_free_bytes/1024),unsigned(h.minimum_free_bytes/1024));
  snprintf(lines[5],72,"Block %u KiB   /   Outside %u%%",unsigned(h.largest_free_block/1024),unsigned(muse_outside_largest(h.total_free_bytes,h.largest_free_block)));
  snprintf(lines[6],72,"Free PSRAM   %u KiB",unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)/1024));
  snprintf(lines[7],72,"LVGL %u B   /   Stack %u B",peak(),stackFree());
  paint(0,24,320,194,[&](Draw&d){
    d.txt(13,30,"Audio diagnostics",15,accent());
    if(p.mode==AudioMode::Lms){
      static const char* const channels[]={"Stereo","Left","Right","Mono"};
      d.txt(231,30,channels[p.lmsChannels & 3],15,accent());
      char levels[64];
      snprintf(levels,sizeof levels,"Clips %u   /   Limited %u",unsigned(p.lmsClips),unsigned(p.lmsLimited));
      d.txt(14,202,levels,12,p.lmsClips?accent():paper,294);
    }
    for(int j=0;j<8;j++)d.txt(14,54+20*j,lines[j],12,j<4?paper:muted,294);
  });
}
struct Marquee {
  char text[300]{};
  int last=-1,excess=0;
  uint32_t since=0,paintedAt=0;
  void line(const char *s,int y,int size,Color c,uint32_t now,bool reset) {
    if(reset||strcmp(text,s)){
      snprintf(text,sizeof text,"%s",s);since=now;last=-1;excess=width(text,size)-138;
    }else if(excess<=0 || now-paintedAt<145)return;
    const int dx=scroll(excess,now-since);
    if(dx==last)return;
    // Keep the text speed independent of the FFT. New metadata paints
    // immediately, but scrolling a long title need not re-rasterize at 15 Hz.
    paintedAt=now;
    last=dx;
    paint(12,y,138,display::font(size)->line_height,[&](Draw& d){
      d.txt(12-dx,y,text,size,c,4096);
    });
  }
};
static void vu(Draw&d,float position){
  d.box(13,145,136,54,0xF5DFB1,7,0xCAAF7C);
  for(int j=0;j<=32;j++){
    float a=(j-16)*.045f;
    const int r=j%4==0?65:70;
    d.stroke(81+75*sinf(a),235-75*cosf(a),81+r*sinf(a),235-r*cosf(a),j>24?0xB72C1B:0x362919,1);
  }
  float a=-.72f+1.44f*std::clamp(position,0.f,1.f);
  d.stroke(81+48*sinf(a),235-48*cosf(a),81+79*sinf(a),235-79*cosf(a),0xC43B1D);
  d.mid(32,178,"VU",12,0x433522);
}
namespace {
// Composite into LVGL's existing RGB565 strip before synchronous SPI transfer.
// The bounding box includes both old and new caps and any bars between them.
struct Bars {
  uint8_t height[19]{};
  Color accent{};
};
uint16_t packed565(Color c){
  return ((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31);
}
void drawBars(void *ctx,const lv_area_t &a,uint16_t *pixels){
  const auto &bars=*static_cast<const Bars*>(ctx);
  const int stride=a.x2-a.x1+1;
  for(int j=0;j<19;++j){
    const int x=13+7*j,y=188-bars.height[j];
    if(x>a.x2||x+4<a.x1||y>a.y2)continue;
    const Color c=mix(blue,bars.accent,255*j/18);
    const uint16_t solid=packed565(c),corner=packed565(mix(bg,c,75)),edge=packed565(mix(bg,c,220));
    const int left=std::max<int>(x,a.x1),right=std::min<int>(x+4,a.x2);
    for(int row=std::max<int>(a.y1,y);row<=std::min<int>(187,a.y2);++row){
      uint16_t *dst=pixels+(row-a.y1)*stride+(left-a.x1);
      const int cap=std::min(row-y,187-row);
      const uint16_t side=cap==0?corner:cap==1?edge:solid;
      for(int col=left;col<=right;++col)*dst++=(col==x||col==x+4)?side:solid;
    }
  }
}
void updateBars(const uint8_t *levels,int max,Color c,bool full){
  static Bars last;
  static bool valid;
  Bars bars;
  bars.accent=c;
  full=full||!valid||last.accent!=c;
  lv_area_t area{150,188,0,0};
  for(int j=0;j<19;++j){
    const int f=j*7*256/18,b=f>>8,frac=f&255;
    const int h=std::clamp((levels[b]*(256-frac)+levels[std::min(b+1,7)]*frac)*49/(max*256),3,49);
    bars.height[j]=h;
    const int old=last.height[j];
    if(!full&&old==h)continue;
    area.x1=std::min<int>(area.x1,13+7*j);
    area.x2=17+7*j;
    area.y1=std::min<int>(area.y1,full?139:188-std::max(old,h));
    area.y2=std::max<int>(area.y2,full?187:189-std::min(old,h));
  }
  if(area.x1>area.x2)return;
  valid=render(area,nullptr,&bars,drawBars);
  if(valid){
    last=bars;
    __atomic_add_fetch(&spectrumCounter,1,__ATOMIC_RELAXED);
  }
}
}
void playback(const PlaybackDisplayData& p,uint32_t now,bool full,bool art,const uint8_t* levels,int max,float pos) {
  if(p.diagnostics){diagnostics(p);return;}
  bool radio=p.mode==AudioMode::Radio,usb=p.mode==AudioMode::UsbAudio;
  const auto c=radio?pink:usb?blue:p.mode==AudioMode::AirPlay?lilac:accent();
  const bool live=p.transport==PlaybackTransport::Normal&&!p.hideTime&&!p.progressKnown&&
                  (radio||p.mode==AudioMode::Lms||p.mode==AudioMode::Sendspin);
  if(full)paint(0,24,320,194,[](Draw&){});
  if(art&&!p.hasCover){
    // Leave the native decoder's 148-pixel square and byte order untouched.
    paint(PLAYBACK_ART_X,PLAYBACK_ART_Y,PLAYBACK_ART_SIZE,PLAYBACK_ART_SIZE,[&](Draw&d){
      const int x=PLAYBACK_ART_X,y=PLAYBACK_ART_Y,mid=x+PLAYBACK_ART_SIZE/2;
      d.box(x,y,PLAYBACK_ART_SIZE,PLAYBACK_ART_SIZE,mix(artBase,c,60),10,card);
      if(usb)d.wave(x+13,y+66,c,18,7,35,4);
      else {
        for(int r=50;r>18;r-=5)d.arc(mid,y+63,r,0,360,mix(artBase,c,95),1);
        d.dot(mid,y+63,19,c);d.dot(mid,y+63,5,dark);
      }
      d.mid(mid,y+118,p.stationBadge?p.stationBadge:radio?"RADIO":usb?"USB":playbackSourceLabel(p.mode),12,c,138);
    });
  }
  static int oldVol=-2,oldSize=0;
  static const char *oldTag=nullptr;
  const char *tag=p.transport==PlaybackTransport::Stopped?"STOPPED":
                  p.transport==PlaybackTransport::Paused?"PAUSED":
                  p.transport==PlaybackTransport::Muted?"MUTED":
                  live?"LIVE":p.hideTime?"STANDBY":usb?"USB IN":p.output.receivingPcm?"PLAYING":"READY";
  if(full||oldVol!=p.volumePercent||oldTag!=tag) {
    paint(11,31,139,27,[&](Draw&d){
      if(p.volumePercent>=0){
        d.speaker(23,44,c,!p.volumePercent);d.progress(40,41,75,p.volumePercent,c,6);
        char v[8];snprintf(v,sizeof v,"%d",p.volumePercent);d.end(149,36,v,12,c);
      }else d.tag(12,33,tag,live?pink:p.transport!=PlaybackTransport::Normal?gold:c);
    });
    oldVol=p.volumePercent;oldTag=tag;
  }
  char first[292];snprintf(first,sizeof first,"%s",p.subtitle?p.subtitle:"");
  char *second=strstr(first," - ");if(second){*second=0;second+=3;}
  const bool hasTitle=p.title&&*p.title;
  const char* title=hasTitle?p.title:*first?first:playbackSourceLabel(p.mode);
  static Marquee titleLine,sub,extra;
  const int size=full||strcmp(titleLine.text,title)?(width(title,22)>138?18:22):oldSize;
  if(full||oldSize!=size)paint(12,61,138,29,[](Draw&){});
  titleLine.line(title,61,size,paper,now,full||oldSize!=size);oldSize=size;
  const bool repeat=hasTitle&&!strcmp(first,title);
  const char* detail=hasTitle&&!repeat?first:second?second:"";
  if(repeat&&p.codec&&!strcmp(detail,p.codec)&&p.output.inputRate)detail="";
  sub.line(detail,92,15,muted,now,full);
  extra.line(hasTitle&&!repeat&&second?second:"",115,12,c,now,full);
  if(pos>=0)paint(12,136,138,64,[&](Draw &d){vu(d,pos);});
  else {
    updateBars(levels,max,c,full);
    static int prevProgress=-2;
    const int pct=!p.hideTime&&p.progressKnown&&p.durationMs?
        int(uint64_t(p.positionMs)*100/p.durationMs):-1;
    if(full||prevProgress!=pct){
      if(pct>=0||!full)paint(12,193,138,7,[&](Draw&d){
        if(pct>=0)d.progress(13,195,135,pct,c,4);
      });
      prevProgress=pct;
    }
  }
  static char lastLine[80];char info[80]{};
  if(!p.hideTime&&p.progressKnown){
    const unsigned elapsed=p.positionMs/1000,duration=p.durationMs/1000;
    if(duration)snprintf(info,sizeof info,"%u:%02u / %u:%02u",elapsed/60,elapsed%60,duration/60,duration%60);
    else snprintf(info,sizeof info,"%u:%02u",elapsed/60,elapsed%60);
  }else if(!p.hideTime){
    const unsigned rate=p.output.inputRate;
    if(rate%1000)snprintf(info,sizeof info,"%s  %u.%u kHz",p.codec?p.codec:"",rate/1000,rate/100%10);
    else if(rate)snprintf(info,sizeof info,"%s  %u kHz",p.codec?p.codec:"",rate/1000);
  }
  if(full||strcmp(lastLine,info)){
    strcpy(lastLine,info);
    paint(11,201,298,17,[&](Draw&d){d.txt(12,201,info,12,muted,292);});
  }
  __atomic_add_fetch(&frameCounter,1,__ATOMIC_RELAXED);
}
} // MusePanel
