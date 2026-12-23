#pragma once
// Runs the LMS browser on the radio: a low priority task does the JSON-RPC
// work, loop() draws the published view. Only loop() touches the TFT.
#include "LmsBrowser.h"

class TFT_eSPI;

bool lmsBrowserAvailable();
bool lmsPageVisible();
void lmsBrowserOffline();
bool lmsBrowserIsOpen();
// home: start at the Home menu; otherwise reopen where the listener left off.
void lmsBrowserOpen(bool home);
void lmsBrowserClose();
void lmsListKey(ListKey key);
void lmsBrowserPauseToggle();   // play/pause on the LMS player
void lmsBrowserRepaint();       // the whole view on the next draw
void lmsBrowserPause();         // pause only (the sleep timer)
void lmsBrowserPlayFrom(int seconds, bool paused);   // the stopped song, from that point
void lmsBrowserSkip(int direction);   // next (+1) or previous (-1) track
bool lmsBrowserAcceptVolume(int level);
void lmsBrowserSetVolume(int level);   // 0..100 on the LMS player

// Called from loop(). Draws while open; closes the browser after a play
// command, "Now Playing", Back on Home, or 30 s without input.
// Returns true while the browser owns the screen.
bool lmsBrowserService(TFT_eSPI& tft);
