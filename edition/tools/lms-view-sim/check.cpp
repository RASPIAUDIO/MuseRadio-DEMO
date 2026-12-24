// Compare incremental updates with a clean render, including scroll gutters.
#include "LmsBrowser.h"
#include <TFT_eSPI.h>
#include <cstring>
#include <string>
char *rpc(const char *body, void *context) {
  std::string s = "{\"result\":{\"count\":20,\"artists_loop\":[";
  for (int i = 1; i <= 20; i++) {
    if (i > 1)
      s += ",";
    s += "{\"id\":" + std::to_string(i) + ",\"artist\":\"" +
         (i == 7 ? "Émilie & the Midnight Orchestra — Live in Paris"
                 : "Artist " + std::to_string(i)) +
         "\"}";
  }
  return strdup((s + "]}}").c_str());
}
int main() {
  LmsBrowser b;
  b.begin(rpc, nullptr, nullptr, "24:0a:c4:00:00:01");
  b.home();
  TFT_eSPI lcd;
  ListView v, prev;
  for (int i = 0; i < 43; i++) {
    if (i == 5)
      b.key(ListKey::Select);
    else if (i > 0)
      b.key(i < 24 ? ListKey::Down : ListKey::Up);
    b.snapshot(v);
    if (i == 5) assert(v.rows && !strcmp(v.title, "Artists"));
    drawListView(lcd, v, i ? &prev : nullptr);
    prev = v;
    TFT_eSPI full;
    drawListView(full, v, nullptr);
    assert(!memcmp(full.screen, lcd.screen, sizeof lcd.screen));
    if (i == 4)
      lcd.save("home.ppm");
    if (i == 11)
      lcd.save("artists.ppm");
  }
  puts("43 incremental views matched full repaint");
}