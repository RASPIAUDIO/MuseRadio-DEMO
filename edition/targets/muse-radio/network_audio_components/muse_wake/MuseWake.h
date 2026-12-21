#pragma once
#include "WakePolicy.h"
#include <cstddef>
namespace MuseWake {
enum { Main=1, Stop=2 };
using Callback=void (*)(unsigned epoch, unsigned event);
// Only the worker initializes or invokes TFLite. Radio code checks the epoch
// again under the same lock that changes consent and audio ownership.
bool start(Callback callback);
void set(unsigned word,unsigned mask,unsigned epoch,unsigned level=0);
unsigned probability();
void feed(const int16_t* mono);
unsigned drops();
unsigned queuePeak();
unsigned queued();
void reference(unsigned source,unsigned hz,const int32_t* pcm,size_t frames);
unsigned echoLag();
unsigned coherence();
unsigned cancelled();
unsigned resyncs();
unsigned suppression();
}
