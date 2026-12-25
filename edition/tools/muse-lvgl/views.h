#pragma once
namespace lab {
using namespace display;
// Preview album buffers are supplied by the host. A device would pass its
// already decoded artwork here instead of shipping demonstration pictures.
static uint16_t assets[2][144*144];
struct Views : Draw {
  State &s;
  void art(int slot,int x,int y){
    static lv_image_dsc_t d[2]{};
    auto &a=d[slot];
    a.header.magic=LV_IMAGE_HEADER_MAGIC;a.header.cf=LV_COLOR_FORMAT_RGB565;
    a.header.w=a.header.h=144;a.header.stride=288;
    a.data_size=sizeof assets[0];a.data=(const uint8_t*)assets[slot];
    lv_draw_image_dsc_t img;lv_draw_image_dsc_init(&img);img.src=&a;
    const lv_area_t region{x,y,x+143,y+143};lv_draw_image(l,&img,&region);
  }
  void status(const char *source,Color accent){
    char num[12]; snprintf(num,sizeof num,"%d",s.volume);
    wifi(22,20,accent);txt(41,10,source,15,paper,152);
    if(s.saved.word && s.saved.armed){
      arc(194,19,11,205,340,aqua,1);arc(194,19,11,25,160,aqua,1);
      stroke(204,15,201,14,aqua,1);stroke(184,23,187,24,aqua,1);
      box(192,13,5,8,aqua,2);arc(194,19,5,0,180,aqua,1);box(193,23,2,3,aqua);
    }
    speaker(227,19,s.muted?rose:muted,s.muted);end(264,11,s.muted?"--":num,12,s.muted?rose:paper);
    battery(282,13,muted);
    box(12,36,296,1,line);
  }
  void eq(int x,int y,int count,Color c,bool still=false){
    for(int j=0;j<count;j++){
      int h=still?3:4+int((.5+.5*std::sin(.74*j+.55*phase)+.35*(1+std::sin(j*3.93+phase*.28)))*(19-.56*j));
      h=std::min(h,y-130);
      box(x+j*7,y-h,5,h,mix(blue,c,255*j/count),2);
    }
  }
  void analog(int x,int y){
    box(x,y,135,55,0xF5DFB1,7,0xCAAF7C);
    int ox=x+67,oy=y+91;
    for(int j=0;j<=32;j++){
      double a=(j-16)*.045;
      auto r=j%4==0?65:70;
      stroke(ox+75*std::sin(a),oy-75*std::cos(a),ox+r*std::sin(a),oy-r*std::cos(a),j>24?0xB72C1B:0x362919,1);
    }
    const double a=-.21+.32*std::sin(phase*.38);
    stroke(ox+43*std::sin(a),oy-43*std::cos(a),ox+79*std::sin(a),oy-79*std::cos(a),0xC43B1D);
    mid(x+19,y+34,"VU",12,0x433522);
  }
  void sleeve(int x,int y,Color c,const char* name,bool usb){
    box(x,y,144,144,mix(artBase,c,60),10,card);
    if(usb){
      for(int i=0;i<18;i++){
        int h=6+int(30*std::abs(std::sin(i*.46))*std::sin((i+1)*.164));
        box(x+11+7*i,y+65-h,4,h*2,mix(blue,lilac,i*14),2);
      }
    } else {
      for(int r=50;r>18;r-=5)arc(x+72,y+61,r,0,360,mix(artBase,c,90),1);
      dot(x+72,y+61,19,c);dot(x+72,y+61,5,dark);
    }
    mid(x+72,y+115,name,12,c,132);
  }
  void player(Page p){
    const bool live=p==Radio||p==Vu||p==NoArt||p==RadioStopped||p==LongTitle;
    const bool usb=p==Usb;
    const bool paused=p==Pause||p==RadioStopped;
    const char* src=live?"Internet radio":p==Spin?"Sendspin":p==Airplay?"AirPlay 2":p==Airplay1?"AirPlay 1":
                    p==Spotify?"Spotify Connect":usb?"USB audio":"Squeezelite";
    const Color c=live?pink:usb?blue:p==Airplay||p==Airplay1?lilac:aqua;
    status(src,c);
    const int st=s.station;
    const char* song=usb?"Muse Radio":p==LongTitle?"Dans la douceur de la nuit":p==NoArt?"Lab FM":live?
                       (st==0?"Daybreak":st==1?"FIP":s.names[st]):p==Spotify?"Odd Hours":"Night Ferry";
    const char* by=usb?"This computer":p==NoArt?"Internet radio":live?(st==0?"Palm FM":st==1?"Jazz Club":"Live stream"):
                   p==Spotify?"Studio 03":"Mira Cove";
    if(live && p!=NoArt && st==0 && p!=LongTitle)art(0,164,50);
    else if(!live&&!usb && p!=Spotify)art(1,164,50);
    else if(p!=LongTitle)sleeve(164,50,c,usb?"USB":p==Spotify?"STUDIO 03":p==NoArt?"RADIO":s.names[st],usb);
    if(live){box(13,50,paused?82:59,21,paused?chip:0x451F2B,8);dot(24,60,3,paused?muted:rose);
      txt(33,53,paused?"Stopped":"LIVE",12,paused?muted:0xFFA9B9);}
    else if(usb){tag(13,49,"USB IN",c);}
    else {tag(13,49,paused?"PAUSED":p==Spin?"SYNCED":"PLAYING",c);}
    if(p==LongTitle){
      int f=phase%100;
      const int last=std::max(0,width(song,18)-140);
      int scroll=last*std::clamp(f<50?f-9:91-f,0,32)/32;
      txt(13-scroll,79,song,18,paper,300);box(0,77,13,26,bg);box(154,77,10,26,bg);
      txt(14,106,s.names[st],15,muted,140);
    }else{
      txt(13,78,song,width(song,22)>141?18:22,paper,144);
      txt(14,106,by,15,muted,140);
    }
    if((p==Vu||s.saved.meters)&&live){analog(14,137);}
    else if(live||usb){
      eq(14,165,19,c,paused);
      txt(14,178,usb?"PCM   44.1 kHz":p==NoArt?"MP3   128 kb/s":"AAC   48 kHz",12,muted,142);
    } else {
      int elapsed=72+(paused?0:(phase/10)%159);
      char position[10];snprintf(position,sizeof position,"%d:%02d",elapsed/60,elapsed%60);
      eq(14,154,19,c,paused);progress(14,167,134,100*elapsed/231,c,4);
      txt(14,179,position,12,c);end(148,179,"3:51",12,muted);
    }
    if(p==LongTitle)sleeve(164,50,c,s.names[st],false);
    if(p==NoArt)foot("Lab FM","RFI Monde","Custom",0);
    else foot("Palm FM","FIP","Culture",live&&st<3?st:-1);
  }
  void icon(int i,int x,int y,Color c){
    switch(i){
      case 0:wifi(x,y+1,c);break;
      case 1:box(x-9,y-7,18,13,c,3);box(x-7,y-5,14,9,card,2);box(x-5,y+7,10,2,c);break;
      case 2:wave(x-8,y,c,5,4,7,2);break;
      case 3:arc(x,y,9,0,360,c,2);dot(x+3,y-3,6,card);break;
      case 4:bars(x-7,y,c);break;
      case 5:mic(x,y,c);break;
      case 6:arc(x,y,8,0,360,c);dot(x,y,3,c);for(int a=0;a<8;++a)dot(x+int(8*std::cos(a*.785)),y+int(8*std::sin(a*.785)),1,c);break;
      case 7:arc(x,y,10,0,360,c);box(x-1,y,2,5,c);dot(x,y-4,1,c);break;
      case 8:clock(x,y,c);break;
      case 9:stroke(x-6,y+1,x+1,y-9,c);stroke(x-6,y+1,x+5,y-1,c);stroke(x+5,y-1,x-1,y+9,c);break;
      case 10:for(int a=-1;a<=1;a+=2){box(x+a*6-4,y-8,9,17,c,2);dot(x+a*6,y+3,3,card);dot(x+a*6,y-4,1,card);}break;
      default:tick(x,y,c);
    }
  }
  Color accent(){
    constexpr Color theme[]={aqua,rose,0xFADA63,0x85E078,lilac,0xE08BE6,0xFFA359,0xD69572};
    return theme[s.saved.theme%8];
  }
  void equalizer(const ListView &v, int index){
    const auto &r=v.row[v.selected];
    Color c=r.editing?gold:accent();
    head("Equalizer",c,r.editing?"EDIT":"10 BANDS");
    txt(18,51,r.name,18);end(301,51,r.value,18,c);
    const char* freq[]={"31","62","125","250","500","1k","2k","4k","8k","16k"};
    for(int j=0;j<10;j++){
      int x=28+29*j;
      const int y=125-3*s.saved.sound.bands[j];
      if(index==j)box(x-13,78,27,120,mix(bg,c,42),7);
      box(x-1,86,3,78,chip,2);
      box(x-6,124,13,2,faint);
      box(x-1,std::min(125,y),3,std::abs(125-y)+1,index==j?c:muted,1);
      box(x-7,y-4,15,9,index==j?c:muted,3);
      mid(x,174,freq[j],12,index==j?c:muted);
    }
    foot("Exit",r.editing?"Save":"Edit","Back");
  }
  void list(const ListView &v,bool presets=false){
    const bool home=!strcmp(v.title,"Settings");
    const char* title=strstr(v.title,"Settings > ")==v.title?v.title+11:v.title;
    const int band=v.listTop+v.selected-5;
    if(v.selected>=0 && !strcmp(title,"Audio") && band>=0 && band<10 && strstr(v.row[v.selected].name,"Hz")){
      equalizer(v,band);return;
    }
    if(v.selected<0 && v.rows>5){
      head(title,accent());
      for(int j=0;j<v.rows;j++){int y=44+23*j;txt(16,y,v.row[j].name,15,muted);
        end(303,y,v.row[j].value,15,paper,154);}
      hint("3   Back");return;
    }
    char pos[20]="";const int at=std::max(0,v.selected-2),start=std::min(at,std::max(0,v.rows-5));
    const int n=v.listSize?v.listSize:v.rows;
    if(v.selected>=0)snprintf(pos,sizeof pos,"%d / %d",v.listTop+v.selected+1,n);
    head(title,accent(),v.position[0]?v.position:pos);
    if(v.message[0]){mid(160,94,v.message,18);mid(160,125,v.detail,15,muted);}
    for(int j=start;j<std::min(v.rows,start+5);j++){
      const ListRow& r=v.row[j];int y=42+(j-start)*32;
      const bool on=j==v.selected;
      Color active=r.editing?gold:accent();
      if(on){box(8,y,300,30,mix(bg,active,42),8);box(8,y+6,3,18,active,2);}
      int x=18;
      if(home){icon(v.listTop+j,27,y+15,on?active:muted);x=47;}
      if(presets){char z[8];snprintf(z,sizeof z,"%02d",j+1);txt(19,y+7,z,12,on?active:muted);x=48;}
      const int yv=y+6;
      int room=294-x;
      if(r.value[0]){
        const int vw=std::min(134,width(r.value,12)+14);
        if(r.editing)box(296-vw,y+4,vw,22,gold,6);
        end(289,y+7,r.value,12,r.editing?dark:on?active:muted,vw-10);
        room-=vw+4;
      }else if(r.folder) {chevron(284,y+15,on?active:faint);room-=17;}
      txt(x,yv,r.name,15,on?active:paper,room);
    }
    if(n>5&&v.selected>=0){
      int h=std::max(10,155*5/n);
      box(312,44,3,155,chip,2);
      box(312,44+(155-h)*std::min(n-5,v.listTop+start)/(n-5),3,h,accent(),2);
    }
    foot("Exit",presets?"Play":"Select","Back");
  }
  void browse(){
    static const char *names[]={"Artists","Albums","Tracks","Playlists","Radio","Favourites"};
    static const char *tracks[]={"Night Ferry","Palm Drive","After Hours","Blue Station","Sunday Walk","My Coast"};
    ListView v{};const bool l=s.page==Library;
    snprintf(v.title,sizeof v.title,"%s",l?(s.library?names[s.library-1]:"Lyrion library"):"Stations");
    v.rows=v.listSize=6;v.selected=s.pick;
    for(int i=0;i<6;i++) {
      auto &r=v.row[i];r.folder=l&&!s.library;
      snprintf(r.name,sizeof r.name,"%s",l?(s.library?tracks[i]:names[i]):s.names[i]);
      if(!l&&s.station==i)strcpy(r.value,"LIVE");
    }
    list(v,!l);
  }
#include "panels.inc"
};
}
