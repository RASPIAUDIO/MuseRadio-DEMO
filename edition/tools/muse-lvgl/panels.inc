  // Inside Views. All transitory events here are samples, handled locally.
  void sketch(int x,int y,int step,Color c) {
    box(x,y,115,98,chip,13,card);
    box(x+9,y+10,65,46,dark,5);
    wave(x+19,y+33,c,9,5,11,3,true);
    auto button=[&](int a,int b,int r,bool on){
      if(on)arc(a,b,r+5+int(std::sin(phase*.55)*1.5),0,360,c,2);
      dot(a,b,r,on?c:faint);dot(a,b,r-3,on?mix(bg,c,85):card);
    };
    button(x+93,y+26,11,step==1);
    button(x+93,y+72,11,step==0||step>=4);
    for(int i=0;i<3;i++)button(x+19+i*21,y+81,5,step==2);
    button(x+40,y+66,5,step==3);tick(x+40,y+66,step==3?c:paper,1);
    dot(x+19,y+66,4,bg);dot(x+61,y+66,4,bg);
    if(step==5)arc(x+93,y+26,15,0,360,muted,1);
  }
  void guide(){
    int n=s.model.tour.page; const auto &step=MuseTour::cards[n];
    const Color c=n==5?gold:n==4?blue:aqua;
    char p[15];snprintf(p,sizeof p,"%d of 6",n+1);
    head("Button guide",c,p);
    for(int j=0;j<6;++j)box(13+j*50,47,44,4,j<=n?c:chip,2);
    sketch(12,75,n,c);
    txt(140,72,step.title,width(step.title,18)>173?15:18,c,175);
    txt(140,108,step.one,width(step.one,15)>173?12:15,paper,173);txt(140,130,step.two,15,paper,173);
    txt(140,152,step.three,15,muted,177);
    foot("Exit",n==5?"Done":"Next","Back");
  }
  void network(){
    auto &w=s.wifi;using P=MuseWifi::Page;
    if(w.page==P::Welcome){
      head("Wi-Fi setup",aqua,"DEMO");
      int n=qrcodegen_getSize(s.qr);
      box(12,52,123,123,0xffffff,7);
      for(int y=0;y<n;++y)for(int x=0;x<n;++x)
        if(qrcodegen_getModule(s.qr,x,y))box(24+x*3,64+y*3,3,3,0);
      txt(150,53,"Scan to join",18,paper);txt(151,86,"MuseRadio-DEMO",15,aqua);
      txt(151,112,"Password",12,muted);txt(151,130,"museradio",15,paper);
      txt(151,160,"192.168.4.1",12,muted);
      hint("Lower dial for manual setup   /   USB on PC",aqua);
    }else if(w.page==P::List){
      head("Choose Wi-Fi",aqua);
      for(int i=0;i<=w.count;++i){
        bool on=i==w.selected;int y=48+i*37;
        if(on)box(12,y,296,33,0x133E39,8);
        if(i<w.count)wifi(34,y+19,on?aqua:muted);else txt(28,y+4,"+",18,muted);
        txt(56,y+7,i==w.count?"Hidden network":w.networks[i].name,15,on?aqua:paper,220);
        chevron(289,y+17,on?aqua:muted);
      }foot("Back","Rescan","Hidden");
    }else if(w.page==P::Name||w.page==P::Password){
      bool ssid=w.page==P::Name;
      head(ssid?"Network name":"Password",aqua,w.ssid);
      char buf[66];memset(buf,'*',sizeof buf);buf[strlen(w.password)]=0;
      box(13,50,294,36,card,7);
      const char* text=ssid?w.ssid:s.reveal?w.password:buf;
      while(width(text,18)>245)++text;
      txt(24,56,text,18);box(26+width(text,18),57,2,21,aqua);
      for(int i=-4;i<=4;++i){
        int x=160+33*i;char z[]={w.keys[(w.cursor+i+w.keyCount)%w.keyCount],0};
        if(!i)box(x-15,103,30,39,aqua,7);
        mid(x,109,z[0]==' '?"_":z,22,!i?dark:std::abs(i)<3?paper:faint);
      }
      mid(160,153,w.message?w.message:"Press the lower dial to add",15,w.message?rose:muted);
      mid(160,179,ssid?"CHECK to continue":"Hold VOL to show    /    CHECK to join",12,aqua);
      foot("Back","Delete","ABC");
    }else{
      head("Wi-Fi",aqua);
      dot(160,87,27,chip);wifi(160,87,aqua);
      mid(160,130,w.page==P::Scanning?"Scanning...":w.page==P::Joining?"Connecting...":"Connected",22);
      mid(160,164,w.ssid,15,aqua);
      hint(w.page==P::Saved?"Press for the button guide":"1   Back");
    }
  }
  void ota(Page p){
    bool ask=p==Confirm, busy=p==Downloading;
    Color c=ask?gold:blue;
    head("Software update",c,"DEMO");
    if(busy){
      mid(160,68,"Downloading",22);
      mid(160,104,"68%",32,blue);progress(28,164,264,68,c,9);hint("Keep your radio powered on",gold);
      return;
    }
    box(12,50,296,43,mix(bg,c,60),10);
    mid(160,57,ask?"Install now?":"Update available",22,c);
    sketch(13,103,ask?5:4,c);
    txt(142,111,"Lower dial",15,c);txt(142,130,ask?"Install update":"Review update",15,paper);
    txt(142,160,"Upper dial",15,muted);txt(142,179,"Remind me later",15,paper);
    hint(ask?"Keep power on during installation":"Press a dial to choose",c);
  }
  void timePanel(Page p){
    const bool paused=p==TimerPaused,done=p==TimerDone;
    if(p==Clock||p==Ringing||p==Snooze){
      mid(160,31,p==Ringing?"Wake up":p==Snooze?"Snoozed":"Friday, 18 December",18,p==Clock?muted:gold);
      mid(160,78,p==Ringing?"07:30":p==Snooze?"07:39":"06:54",54);
      clock(91,171,gold);txt(110,161,p==Ringing?"Palm FM":p==Snooze?"In 9 minutes":"07:30   Palm FM",15,gold);
      if(p==Ringing)hint("1   Snooze       CHECK   Stop");
      return;
    }
    head(p==Timers?"Timers":"Kitchen timer",gold,"ASSIST");
    if(p==Timers) {
      const char* name[]={"Tea","Pasta","Oven"};const char* left[]={"00:45","06:28","18:35"};
      for(int j=0;j<3;j++){int y=48+53*j;txt(16,y,name[j],18);end(301,y,left[j],18,gold);
        progress(16,y+29,286,23+30*j,j==0?gold:aqua,5);}
      hint("3 active timers");return;
    }
    int left=done?0:paused?388:std::max(0,388-phase/10);
    char remaining[10];snprintf(remaining,sizeof remaining,"%02d:%02d",left/60,left%60);
    Color c=paused?muted:left==0?aqua:gold;
    arc(160,122,75,0,360,chip,7);arc(160,122,75,270,270+(left?left*360/600:360),c,7);
    mid(160,86,remaining,32);mid(160,133,left==0?"Time's up":paused?"Paused":"Pasta",15,c);
    hint(left==0?"Press to dismiss":"Home Assistant",c);
  }
  void voice(Page p){
    const bool answer=p==Reply||p==Question;
    head("Assist",p==Listen?rose:lilac,answer?"REPLY":p==Thinking?"THINKING":"MIC ON");
    if(p==Listen)mic(243,18,rose);
    if(!answer) {
      wave(47,98,p==Thinking?lilac:aqua,33,7,30,4,true);
      mid(160,153,p==Listen?"Listening...":"One moment...",22);
    }else{
      wave(24,81,lilac,6,6,15,3,true);
      txt(78,70,p==Reply?"Good morning":"One more thing",18,lilac);
      txt(24,119,p==Reply?"Your first alarm is set":"Which room should",18);
      txt(24,145,p==Reply?"for 7:30 tomorrow.":"play the music?",18);
    }
    hint(p==Question?"Listening for your reply":"Home Assistant",lilac);
  }
  void paint(){
    auto p=s.page;
    if(p<=NoArt||p==Airplay1||p==LongTitle||p==Pause||p==RadioStopped){player(p);return;}
    if(p==Menu){if(s.model.tour.active())guide();else list(s.rows);return;}
    if(p==Wireless){network();return;}
    if(p==Library||p==StationList){browse();return;}
    if(p>=Update&&p<=Downloading){ota(p);return;}
    if((p>=Ringing&&p<=TimerDone)||p==Snooze){timePanel(p);return;}
    if(p>=Listen&&p<=Question){voice(p);return;}
    if(p==Dark)return;
    if(p==Welcome){
      wave(122,82,aqua,9,9,23,5,true);mid(160,131,"Muse Radio",22);
      mid(160,171,"RASPIAUDIO",12,muted);progress(93,201,134,59,aqua,3);return;
    }
    if(p==Pin){
      head("Pair Sendspin",aqua);mid(160,64,"Enter this code in",15,muted);
      mid(160,87,"Music Assistant",18);mid(160,125,"602 193",32,aqua);
      hint("Example pairing code");return;
    }
    if(p==Volume||p==Mute){
      bool silent=p==Mute||s.muted;Color c=silent?rose:aqua;
      arc(160,127,92,145,395,chip,9);arc(160,127,92,145,145+s.volume*250/100,c,9);
      speaker(160,84,c,silent);char v[8];snprintf(v,sizeof v,"%d",s.volume);
      mid(160,silent?120:101,silent?"Muted":v,silent?22:54,paper);
      hint("Upper dial   /   Press to mute",muted);return;
    }
    if(p==Diagnostics||p==AudioInfo){
      head(p==Diagnostics?"Diagnostics":"Audio info",aqua,"PREVIEW");
      const char* names[]={"Input","Codec","Output","Wi-Fi","Buffer gaps"};
      const char* data[]={"Internet radio","AAC","48 kHz","-51 dBm","0"};
      for(int j=0;j<5;j++){txt(18,50+31*j,names[j],15,muted);end(302,50+31*j,data[j],15,paper);}
      hint("Press to return");return;
    }
    if(p==Share){
      head("Sendspin share",gold);mic(160,73,gold);
      mid(160,104,"Choose an input",18);
      mid(160,149,"1   USB audio      2   Microphone",15,paper);
      hint("CHECK   Cancel");return;
    }
    struct Note{Page id;const char*title,*a,*b; Color color;};
    static const Note notes[]={
      {CalibrationSaved,"Audio","Correction saved","Calibration applied.",aqua},
      {Shortcut,"Home Assistant","Shortcut selected","Demo only",lilac},
      {Shared,"Sendspin","Sharing preview","No audio is transmitted.",rose},
      {Amp,"Speaker mode","Power off for 5 seconds","Use the switch on the back.",gold},
      {Favourite,"Favourites","Save Palm FM?","Hold 1 to save this station.",gold},
      {Stored,"Favourites","Station saved","1   Palm FM",aqua},
      {Offline,"Network","Wi-Fi lost","Reconnecting...",rose},
      {LowBattery,"Battery","Battery low","Connect USB power.",rose},
      {Party,"Multiroom","Sharing audio","2 radios   /   Stereo",aqua},
      {Wake,"Local microphone","Hey Jarvis","Wake word detection is on.",aqua},
      {AssistOff,"Assist","Offline","Home Assistant is unavailable.",gold},
      {Alert,"Home Assistant","Front door","Someone is at the door.",lilac},
      {Done,"Software update","Update installed","Restarting Muse Radio...",aqua},
      {Factory,"System","Factory reset","This clears all saved settings.",rose},
      {ResetWarning,"Wi-Fi","Forget networks?","Saved Wi-Fi details will be lost.",rose}
    };
    for(auto &t:notes)if(t.id==p){
      head(t.title,t.color);dot(160,80,24,mix(bg,t.color,50));
      if(p==Wake)mic(160,80,aqua);
      else if(p==Shared)mic(160,80,rose);
      else if(p==Party)icon(10,160,80,aqua);
      else if(t.color==aqua)tick(160,80,aqua,3);
      else mid(160,65,"!",22,t.color);
      mid(160,119,t.a,18,paper);mid(160,151,t.b,15,muted);hint("Press to return",t.color);
    }
  }