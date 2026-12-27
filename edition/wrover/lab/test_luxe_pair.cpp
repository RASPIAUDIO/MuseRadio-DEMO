#include "../board/Controls.h"
#include <cassert>
#include <cstdio>
int main() {
  Board::PairKeys keys;
  bool fire;
  assert(keys.poll(true,true,0,fire) && !fire);
  assert(keys.poll(true,true,5000,fire) && !fire);
  assert(!keys.poll(false,false,5050,fire));
  assert(!keys.poll(true,false,5100,fire));
  assert(keys.poll(true,true,5200,fire) && !fire);
  assert(keys.poll(true,true,7199,fire) && !fire);
  assert(keys.poll(true,true,7200,fire) && fire);
  assert(keys.poll(true,true,10000,fire) && !fire);
  assert(keys.poll(false,true,10001,fire) && !fire);
  assert(keys.poll(true,true,10005,fire) && !fire);
  assert(!keys.poll(false,false,10040,fire) && !fire);
  assert(keys.poll(true,true,11000,fire) && !fire);
  assert(keys.poll(false,true,11500,fire) && !fire);
  assert(keys.poll(false,true,14000,fire) && !fire);
  assert(!keys.poll(false,false,14040,fire));
  assert(!keys.poll(false,true,15000,fire));
  puts("PASS Luxe +/- hold, release, accidental chord and boot lockout");
}
