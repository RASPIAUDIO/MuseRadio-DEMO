#pragma once
#include "lvgl.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

LV_FONT_DECLARE(muse12)
LV_FONT_DECLARE(muse15)
LV_FONT_DECLARE(muse18)
LV_FONT_DECLARE(muse22)
LV_FONT_DECLARE(muse32)
LV_FONT_DECLARE(muse54)

namespace display {
using Color=uint32_t;
// Unpainted pixels on every screen clear to RGB565 zero. Keep the original
// colour mix on the right-hand artwork tile, independent of the canvas.
constexpr Color bg=0x000000, artBase=0x071019, paper=0xF5F9FF, muted=0xA8BDC9, faint=0x778F9F, line=0x213341,
                card=0x132331, chip=0x203648, aqua=0x53F0C1, blue=0x69BBFF, rose=0xFF706D,
                pink=0xFF78AD, gold=0xFFBE60, lilac=0xB296FF, dark=0x05151B;
inline Color mix(Color a,Color b,int amount) {
  Color v=0;
  for(int s=0;s<24;s+=8)
    v|=(((a>>s&255)*(255-amount)+(b>>s&255)*amount)/255)<<s;
  return v;
}
inline const lv_font_t *font(int size) {
  switch(size){case 12:return &muse12; case 18:return &muse18; case 22:return &muse22;
    case 32:return &muse32;case 54:return &muse54;default:return &muse15;}
}
inline int width(const char *s,int size,int gap=0){
  lv_point_t m{};lv_text_get_size(&m,s,font(size),gap,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);return m.x;
}

struct Draw {
  lv_layer_t *l;
  int phase;
  void box(int x,int y,int w,int h,Color c,int radius=0,Color bottom=0) {
    if(w<1 || h<1)return;
    lv_area_t a{x,y,x+w-1,y+h-1};
    lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.bg_color=lv_color_hex(c);d.radius=radius;
    if(bottom){d.bg_grad.dir=LV_GRAD_DIR_VER;d.bg_grad.stops_count=2;
      d.bg_grad.stops[0]={lv_color_hex(c),LV_OPA_COVER,0};
      d.bg_grad.stops[1]={lv_color_hex(bottom),LV_OPA_COVER,255};}
    lv_draw_rect(l,&d,&a);
  }
  void dot(int x,int y,int r,Color c){box(x-r,y-r,2*r+1,2*r+1,c,r+1);}
  void stroke(int x,int y,int xx,int yy,Color c,int w=2) {
    lv_draw_line_dsc_t d;lv_draw_line_dsc_init(&d);
    d.color=lv_color_hex(c);d.width=w;d.p1.x=x;d.p1.y=y;d.p2.x=xx;d.p2.y=yy;
    d.round_start=d.round_end=true;lv_draw_line(l,&d);
  }
  void arc(int x,int y,int r,int a,int end,Color c,int w=2) {
    if(end<=a) return;
    lv_draw_arc_dsc_t d;lv_draw_arc_dsc_init(&d);d.center={x,y};d.radius=r;d.width=w;
    d.start_angle=a;d.end_angle=end;d.color=lv_color_hex(c);d.rounded=true;lv_draw_arc(l,&d);
  }
  // x is the left, centre or right anchor. Use a single baseline per row.
  void txt(int x,int y,const char *s,int size=15,Color c=paper,int limit=320,int align=0,int gap=0){
    if(!s||!*s||limit<1)return;
    char clipped[256]; int w=width(s,size,gap);
    if(w>limit){
      snprintf(clipped,sizeof clipped,"%.249s",s);
      int n=strlen(clipped);
      while(w>limit && n>0){
        do{--n;}while(n>0 && (clipped[n]&0xc0)==0x80);
        strcpy(clipped+n,"…");w=width(clipped,size,gap);
      }
      s=clipped;
    }
    const lv_font_t *f=font(size);
    x-=align==1?w/2:align==2?w:0;
    lv_draw_label_dsc_t d;lv_draw_label_dsc_init(&d);d.text=s;d.text_local=1;
    d.font=f;d.letter_space=gap;d.color=lv_color_hex(c);
    lv_area_t a{x,y,x+w+1,y+f->line_height};
    lv_draw_label(l,&d,&a);
  }
  void mid(int x,int y,const char*s,int size=15,Color c=paper,int max=310){txt(x,y,s,size,c,max,1);}
  void end(int x,int y,const char*s,int size=15,Color c=paper,int max=310){txt(x,y,s,size,c,max,2);}
  void tag(int x,int y,const char*s,Color c=aqua){
    const int w=width(s,12)+18;box(x,y,w,22,mix(bg,c,41),7);mid(x+w/2,y+3,s,12,c);
  }
  void tick(int x,int y,Color c,int w=2){stroke(x-6,y,x-2,y+4,c,w);stroke(x-2,y+4,x+6,y-5,c,w);}
  void chevron(int x,int y,Color c,int dir=1){
    stroke(x-2*dir,y-5,x+3*dir,y,c);stroke(x+3*dir,y,x-2*dir,y+5,c);
  }
  void wifi(int x,int y,Color c){
    arc(x,y+5,14,225,315,c);arc(x,y+5,9,225,315,c);dot(x,y+3,2,c);
  }
  void speaker(int x,int y,Color c,bool mute=false){
    box(x-8,y-3,4,7,c,1);for(int i=0;i<5;i++)box(x-5+i,y-3-i,1,7+i*2,c);
    if(mute){stroke(x+3,y-3,x+9,y+3,c);stroke(x+3,y+3,x+9,y-3,c);}
    else { arc(x-1,y,6,320,400,c);arc(x-1,y,10,322,398,c); }
  }
  void battery(int x,int y,Color c){
    box(x,y,22,12,c,3);box(x+1,y+1,20,10,bg,2);box(x+3,y+3,12,6,c,1);box(x+23,y+4,2,4,c,1);
  }
  void wave(int x,int y,Color c,int n=5,int step=5,int h=10,int bar=3,bool moving=false){
    for(int i=0;i<n;++i){
      int a=3+int(h*(.5+.5*std::sin(1.7*i+(moving?.44*phase:0)))*(.3+.7*std::sin(3.14159*(i+1)/(n+1))));
      box(x+step*i,y-a,bar,2*a,c,bar/2+1);
    }
  }
  void headphones(int x,int y,Color c){
    arc(x,y,9,180,360,c);box(x-9,y,5,7,c,2);box(x+4,y,5,7,c,2);
  }
  void mic(int x,int y,Color c){
    box(x-3,y-10,7,13,c,4);arc(x,y-1,8,0,180,c);box(x-1,y+6,3,4,c);box(x-4,y+9,9,2,c);
  }
  void clock(int x,int y,Color c){arc(x,y,9,0,360,c);stroke(x,y-5,x,y,c);stroke(x,y,x+4,y+2,c);}
  void bars(int x,int y,Color c){for(int i=0;i<3;i++){int a=(i==1?-3:3);box(x+i*7,y-8,2,17,c);dot(x+1+i*7,y+a,3,c);}}
  void foot(const char*a,const char*b,const char*c,int active=-1){
    box(12,207,296,1,line);
    const char* names[]={a,b,c};
    for(int i=0;i<3;i++){
      const int x=13+100*i;bool on=i==active;
      box(x,215,18,18,on?aqua:chip,6);
      mid(x+9,216,i==0?"1":i==1?"2":"3",12,on?dark:paper);
      txt(x+23,216,names[i],12,on?aqua:muted,74);
    }
  }
  void hint(const char *s,Color color=muted){
    box(12,207,296,1,line);mid(160,216,s,12,color,303);
  }
  void progress(int x,int y,int w,int pct,Color c,int h=5){
    box(x,y,w,h,chip,h/2);box(x,y,w*std::clamp(pct,0,100)/100,h,c,h/2);
  }
  void head(const char*title,Color c=aqua,const char*right=nullptr){
    box(13,11,4,17,c,2);txt(25,9,title,15,paper,right?190:236);
    if(right)end(307,10,right,12,c,91);else{wifi(260,20,c);battery(282,13,muted);}
    box(12,36,296,1,line);
  }
};
}
