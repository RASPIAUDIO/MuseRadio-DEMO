// Reproduce a live edge that stays late even after the input rate recovers.
// Only hardware time, clocks and the FIFO are synthetic. Compile via the .sh.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "audio_timing.h"

enum { SAMPLES = 352, RATE = 44100 };
static const uint32_t base = UINT32_MAX - 100000;  // cross RTP wrap
static int64_t now;
static int front;
static struct {
    audio_frame_header_t h;
    int16_t pcm[2*SAMPLES];
} item;
static int64_t us(int n) { return (int64_t)n*SAMPLES*1000000/RATE; }
int64_t esp_timer_get_time(void) { return now; }
bool audio_output_get_pipeline_us(int64_t *t, uint32_t *delay) {
    *t = now;
    *delay = 0;
    return true;
}
uint32_t audio_output_get_hardware_latency_us(void) {return 0;}
bool audio_stream_uses_buffer(audio_stream_type_t t) {return t==AUDIO_STREAM_BUFFERED;}
void audio_buffer_flush(audio_buffer_t *b) { b->count=0; }
int audio_buffer_get_frame_count(audio_buffer_t *b) {return b->count;}
bool audio_buffer_peek_newest_rtp(audio_buffer_t *b, uint32_t *ts) {return false;}
bool audio_buffer_bulk_start_rtp(audio_buffer_t *b, uint32_t *ts) {return false;}
bool audio_buffer_take(audio_buffer_t *b, void **p, size_t *n, TickType_t ticks) {
    if (!b->count) return false;
    b->count--;
    item.h=(audio_frame_header_t){base+(uint32_t)front*SAMPLES,SAMPLES,2,0};
    for(int k=0;k<2*SAMPLES;k++)item.pcm[k]=front+1;
    front++;
    *p=&item;
    *n=sizeof(item);
    return true;
}
void audio_buffer_return(audio_buffer_t *b, void *p) {assert(p==&item);}

static void run(int deficit, bool tcp, bool burst) {
    audio_timing_t t;
    audio_buffer_t b={0};
    audio_stats_t stats={0};
    audio_stream_t s={.type=tcp?AUDIO_STREAM_BUFFERED:AUDIO_STREAM_REALTIME,
        .format={.codec="ALAC",.sample_rate=RATE,.channels=2,.frame_size=SAMPLES}};
    int16_t out[706];
    front=0;
    now=1000000;
    audio_timing_init(&t,BYTES_PER_FRAME);
    assert(t.pending_frame);
    audio_timing_set_format(&t,&s.format);
    audio_timing_set_anchor(&t,&s.format,77,(now+5000)*1000,base);
    int last=0, rendered=0, final=0;
    for(int tick=0;tick<6000;tick++) {
        now=1000000+us(tick);
        // 4 frames in reserve. Lose 18 frame periods (~144 ms) over one
        // second, then sustain 125.28 packets/s with the original PTP anchor.
        int lost=tick<286?0:(tick<411?(tick-286)*deficit/125:deficit);
        // For a burst test the sender catches up all at once. The receiver
        // must drain the backlog, rather than adding a permanent delay.
        if (burst) lost=(tick>=300 && tick<326)?tick-299:0;
        b.count=4+tick-lost-front;
        assert(b.count>=0);
        size_t n=audio_timing_read(&t,&b,&s,&stats,out,353);
        if(n && out[0]){
            assert(out[0]>last && out[0]==out[1]);
            last=out[0];
            rendered++;
            final+=(tick>=5000);
        }
    }
    printf("%s burst=%d lost periods=%d rendered=%d final_1000=%d late=%u empty=%u\n",
           tcp?"TCP":"UDP",burst,deficit,rendered,final,stats.late_frames,stats.buffer_underruns);
    fflush(stdout);
    assert(rendered==(int)stats.played_blocks);
    if(!deficit && !burst) assert(rendered==6000 && !stats.late_frames);
    if(burst) assert(final==1000 && stats.late_frames>0);
    if(tcp && deficit)assert(final==1000 && rendered>5940);
    // The TCP recovery path must not alter UDP timing.
#ifdef CHECK_MARGIN
    if(tcp && deficit)assert(stats.tcp_recoveries>0 && t.tcp_extra_us<=500000);
    else assert(!stats.tcp_recoveries && !t.tcp_extra_us);
    uint32_t before=t.tcp_extra_us;
    audio_timing_set_anchor(&t,&s.format,77,now*1000,base);
    assert(t.tcp_extra_us==before);
    audio_timing_set_anchor(&t,&s.format,78,now*1000,base);
    assert(!t.tcp_extra_us);
    t.tcp_extra_us=42000;
    audio_timing_set_playing(&t,false);
    assert(!t.tcp_extra_us && !t.late_drop_active);
    t.tcp_extra_us=42000;
    audio_timing_reset_continuity(&t);
    assert(!t.tcp_extra_us);
#endif
    free(t.pending_frame);
}
int main(void) {
    run(0,true,false);
    run(0,false,false);
    run(0,true,true);
    run(18,false,false);
    run(18,true,false);
}
