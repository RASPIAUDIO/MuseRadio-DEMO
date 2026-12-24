// Real stock font data on a host canvas, including clipped scrolling.
#include "LmsBrowser.h"
#include "MuseText.h"
#include <TFT_eSPI.h>
#include "Font32rle.c"
#include <string>

struct Canvas : TFT_eSPI {
  int textWidth(const char* s, int f) {
    int w = 0;
    for (; *s; ++s) {
      assert(*s >= 32 && *s < 127);
      w += f == 4 ? widtbl_f32[*s-32] : widtbl_f16[*s-32];
    }
    return w;
  }
  void fillRect(int x, int y, int w, int h, int color) {
    assert(y >= 24 && y+h <= 240);
    for (int r = y; r < y+h; ++r)
      for (int j = x; j < x+w; ++j)
        if (j >= 0 && j < 320) screen[r][j] = color;
  }
  void drawString(const char* s, int x, int y, int f) {
    if (f == 2) {
      TFT_eSPI::drawString(s,x,y,f);
      return;
    }
    for (; *s; ++s) {
      const int i = *s-32;
      const int w = widtbl_f32[i];
      auto p = chrtbl_f32[i];
      int pos = 0;
      while (pos < 26*w) {
        const int run = *p++;
        for (int j = 0; j <= (run & 127); ++j, ++pos)
          if (run & 128) fillRect(x + pos%w, y + pos/w, 1, 1, fg);
      }
      assert(pos == 26*w);
      x += w;
    }
  }
  void row(const char* s, int x, int y, int f, int color = TFT_WHITE) {
    MuseText::Line<192> line(s);
    setTextColor(color,TFT_BLACK);
    assert(textWidth(line.base, f) + x <= 320);
    line.draw(*this,x,y,f,color,TFT_BLACK);
  }
};

static char* list(const char*, void*) {
  return strdup(R"({"result":{"count":7,"artists_loop":[
    {"id":1,"artist":"Bärbel Müller"},{"id":2,"artist":"Die Ärzte"},
    {"id":3,"artist":"Köln und Düsseldorf"},{"id":4,"artist":"Grüße aus München"},
    {"id":5,"artist":"Österreich"},{"id":6,"artist":"Über die Straße"},
    {"id":7,"artist":"Weiß & Söhne – Die schönsten Lieder für Groß und Klein"}]}})");
}

int main() {
  const char* text = "ÄÖÜ äöü ß ẞ";
  char out[80];
  browserFoldText(text,out,sizeof out);
  assert(!strcmp(out,text));
  browserFoldText("Émilie — François",out,sizeof out);
  assert(!strcmp(out,"Emilie - Francois"));
  MuseText::Line<32> french("Émilie — François");
  assert(!strcmp(french.base,out));
  browserFoldText("1Ü2",out,3);
  assert(!strcmp(out,"1"));
  browserFoldText("1Ü2",out,4);
  assert(!strcmp(out,"1Ü"));
  browserFoldText("U\u0308",out,3);
  assert(!out[0]);
  for (const char* s : {"\xc3","\xe1\xba","o\xcc","\xcc","\xf0\x9f"}) {
    browserFoldText(s,out,sizeof out);
    MuseText::Line<8> bad(s);
    assert(bad.count < 8);
  }
  MuseText::Line<32> glyphs(text);
  assert(!strcmp(glyphs.base,"AOU aou b B"));
  Canvas a,b;
  for (int font : {2,4}) {
    a.row(text,8,36,font);
    b.row("A\u0308O\u0308U\u0308 a\u0308o\u0308u\u0308 ß ẞ",8,36,font);
    assert(!memcmp(a.screen,b.screen,sizeof a.screen));
    for (const char* u : {"Ä","Ö","Ü","ä","ö","ü","ß","ẞ"}) {
      Canvas original, ascii;
      MuseText::Line<8> one(u);
      original.row(u,8,40,font);
      ascii.row(one.base,8,40,font);
      assert(memcmp(original.screen,ascii.screen,sizeof ascii.screen));
    }
    for (int px = 0; px < 200; ++px) {
      MuseText::Line<24> clipped("Übüng Straße ÄÖÜ ß");
      clipped.fit(a,font,px);
      assert(a.textWidth(clipped.base,font) <= px);
    }
  }
  Canvas entire, shifted;
  entire.row("Grüße ÄÖÜ München",0,36,4);
  for (int offset = 1; offset <= 120; ++offset) {
    memset(shifted.screen,0,sizeof shifted.screen);
    shifted.row("Grüße ÄÖÜ München",-offset,36,4);
    for (int r = 24; r < 66; ++r)
      assert(!memcmp(entire.screen[r]+offset,shifted.screen[r],(320-offset)*2));
  }
  Canvas playback;
  playback.row("SQUEEZELITE",12,36,2,0x07ff);
  playback.row("Grüße aus München",12,64,4);
  playback.row("Die Ärzte",12,96,2);
  playback.row("Über die Straße",12,116,2,0xad55);
  playback.row("ÄÖÜ   äöü   ß   ẞ",12,158,4);
  playback.row("ÄÖÜ   äöü   ß   ẞ",12,190,2);
  playback.save("german-text.ppm");
  LmsBrowser lms;
  lms.begin(list,nullptr,nullptr,"24:0a:c4:00:00:01");
  lms.home();
  for (int i = 0; i < 4; ++i) lms.key(ListKey::Down);
  lms.key(ListKey::Select);
  TFT_eSPI lcd;
  ListView prev{}, view{};
  for (int i = 0; i < 7; ++i) {
    if (i) lms.key(ListKey::Down);
    lms.snapshot(view);
    assert(view.rows == 7 && !strcmp(view.row[3].name,"Grüße aus München"));
    drawListView(lcd,view,i ? &prev : nullptr);
    TFT_eSPI clean;
    drawListView(clean,view,nullptr);
    assert(!memcmp(clean.screen,lcd.screen,sizeof lcd.screen));
    if (i == 3) lcd.save("german-list.ppm");
    prev = view;
  }
  puts("PASS German labels, both fonts, decomposed umlauts, fit, scroll and LMS repaint");
}