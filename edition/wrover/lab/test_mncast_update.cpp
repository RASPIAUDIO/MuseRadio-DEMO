// g++ -std=c++17 -I wrover/portal wrover/lab/test_mncast_update.cpp -o /tmp/mn-ota
#include "../board/MnUpdateScreen.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace MnUpdate;
int main() {
  for(uint32_t start:{0u,UINT32_MAX-9000u}) {
    Schedule check;
    assert(!check.due(start,false));
    assert(!check.due(start,true));
    assert(!check.due(start+44000,true));
    assert(!check.due(start+44001,false));
    assert(!check.due(start+45000,true));
    assert(!check.due(start+89999,true));
    assert(check.due(start+90000,true));
    check.checked(start+90000,false);
    uint32_t next=start+90000+Schedule::retry;
    assert(!check.due(next-1,true));
    assert(check.due(next,true));
    for(unsigned day=0;day<100;day++) {
      check.checked(next,true);
      next+=Schedule::day;
      assert(!check.due(next-1,true));
      assert(check.due(next,true));
    }

    Prompt p;
    auto notice=frame(Notice,76),review=frame(Review,76);
    painted.store(0);
    p.show(Notice,76);
    p.tick(start,true);
    assert(!p.input(start+800,notice,false) && p.card==notice);
    painted.store(notice);
    p.tick(start,true);
    assert(!p.input(start+600,notice,false) && p.card==review);
    assert(!p.input(start+1600,notice,false)); // old frame
    assert(!p.input(start+1600,review,false)); // OLED has not shown the review
    painted.store(review);
    p.tick(start+1700,true);
    assert(!p.input(start+2200,review,false)); // quick double click
    assert(!p.input(start+2300,frame(Review,77),false));
    assert(p.input(start+2400,review,false)==76);
    assert(!p.input(start+2500,review,true) && !p.card);
    for(bool cancel:{false,true}) {
      p.show(Notice,76);
      painted.store(notice);
      p.tick(start,true);
      if(cancel) assert(!p.input(start+1000,notice,true));
      else p.tick(start+20000,true);
      assert(!p.card);
    }
    for(int cause=0;cause<3;cause++) {
      p.show(Review,76);
      painted.store(review);
      p.tick(start,true);
      if(cause==1) painted.store(0); // pairing, PTT or I2C failure
      p.tick(start+(cause==0?30000:900),cause!=2);
      assert(!p.card && !p.input(start+31000,review,false));
    }
    for(auto view:{Installed,Interrupted,Installing}) {
      p.show(view,75);
      painted.store(p.card);
      p.tick(start,false);
      assert(!p.input(start+1100,p.card,false));
      p.tick(start+5000,false);
      assert(bool(p.card)==(view==Installing));
    }
  }
  for(auto page:{Notice,Review,Installing,Installed,Interrupted}) {
    for(unsigned v:{76u,999999u}) {
      unsigned filled=0;
      for(int y=0;y<8;y++) {
        uint8_t bytes[130]{};
        bytes[0]=bytes[129]=0x55;
        Board::Screen::updateRow(bytes+1,y,frame(page,v));
        assert(bytes[0]==0x55 && bytes[129]==0x55);
        for(int i=1;i<=128;i++) filled+=bytes[i]!=0;
      }
      assert(filled);
    }
  }
  puts("PASS MnCast OTA timing, rollover, positive two-step consent, dismissal, timeouts, lost display and OLED bounds");
}
