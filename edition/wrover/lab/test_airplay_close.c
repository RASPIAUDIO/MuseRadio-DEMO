// Socket lifetime regression. The real reader and teardown functions run in
// separate threads. No codec, timing or AirPlay handshake is needed here.
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>
#include <time.h>
#define ESP_LOGI(...)
#define ESP_LOGW(...)
#define ESP_LOGE(...)
#define ESP_ERR_INVALID_STATE -1
#define ESP_OK 0
#define ESP_FAIL -1
#define pdPASS 1
#define pdFAIL 0
#define CONFIG_LWIP_TCP_WND_DEFAULT 23040
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_SPIRAM 2
#define MALLOC_CAP_8BIT 4
#define heap_caps_get_free_size(x) 30000
#define heap_caps_malloc(n,caps) malloc(n)
#define heap_caps_free(p) free(p)
#define pdMS_TO_TICKS(t) (t)
#define vTaskDelay(ms) usleep(1000*(ms))
#define vTaskDeleteWithCaps(p) ((void)0)
typedef int BaseType_t, esp_err_t;
typedef struct {
  int buffered_listen_socket, buffered_client_socket;
  uint16_t buffered_port;
  void *buffered_task_handle;
  uint8_t *buffered_recv_buffer, *decrypt_buffer;
  size_t decrypt_buffer_size;
  struct { bool playing; } timing;
  struct { unsigned packets_received, packets_dropped, tcp_work_us, decrypt_errors,
                    last_timestamp, last_seq; } stats;
  unsigned blocks_read, blocks_read_in_sequence;
} audio_receiver_state_t;
typedef struct { atomic_bool running; audio_receiver_state_t *ctx; } audio_stream_t;
typedef struct {
  int (*start)(audio_stream_t*,uint16_t);
  void (*stop)(audio_stream_t*);
  void *receive_packet,*decrypt_payload;
  uint16_t (*get_port)(audio_stream_t*);
  bool (*is_running)(audio_stream_t*);
  void (*destroy)(audio_stream_t*);
} audio_stream_ops_t;
#define audio_stream_state(s) ((s)->ctx)
#define audio_buffer_is_nearly_full(b) false
#define audio_stream_accept_timestamp(s,t) true
#define audio_crypto_decrypt_buffered(e,p,n,d,c) ((int)(c))
static atomic_int frames, reads, foreign_close;
#define audio_stream_process_accepted_frame(s,t,d,n) (atomic_fetch_add(&frames,1)>=0)
static int64_t esp_timer_get_time(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC,&t);
  return t.tv_sec*1000000LL+t.tv_nsec/1000;
}
static pthread_t controller,worker;
static int pairfd[2], accepted;
static int test_accept(int listener,void *addr,void *len) {
  if(!accepted++) return pairfd[0];
  errno=EAGAIN;
  return -1;
}
static ssize_t test_recv(int fd,void* p,size_t n,int flags) {
  atomic_fetch_add(&reads,1);
  return recv(fd,p,n,flags);
}
static int test_close(int fd) {
  if(pthread_equal(controller,pthread_self()) && fd==pairfd[0]) {
    foreign_close++;
    shutdown(fd,SHUT_RDWR);
  }
  return close(fd);
}
static void (*start_worker)(void*);
static void *task(void *p) { start_worker(p); return NULL; }
static int launch(void (*fn)(void*),void *p,void **handle) {
  *handle=p;
  start_worker=fn;
  assert(!pthread_create(&worker,NULL,task,p));
  return pdPASS;
}
#define xTaskCreatePinnedToCoreWithCaps(fn,name,stack,p,prio,h,core,caps) launch(fn,p,h)
#define socket_utils_bind_tcp_listener(p,b,n,bound) open("/dev/null",O_RDONLY)
#define accept test_accept
#define recv test_recv
#define close test_close
#include "audio_stream_buffered.c"
#undef close
static void wait_for(atomic_int *counter,int target) {
  for(int tries=0; tries<1200 && *counter<target; ++tries) usleep(1000);
  assert(*counter>=target);
}
int main(void) {
  controller=pthread_self();
  audio_receiver_state_t state={0};
  audio_stream_t s={.ctx=&state};
  state.timing.playing=true;
  const uint8_t packet[16]={0,16,0,0,0,1,0,0,0,2};
  for(int i=0;i<16;++i) {
    reads=frames=accepted=0;
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,pairfd));
    assert(buffered_start(&s,7000)==ESP_OK);
    wait_for(&reads,1);
    if(i%2==0) {
      assert(write(pairfd[1],packet,1)==1);
      wait_for(&reads,2);
      if(!i) {
        usleep(270000); // Longer than two receive timeouts, still the same packet.
        assert(write(pairfd[1],packet+1,15)==15);
        wait_for(&frames,1);
      }
    }
    int64_t before=esp_timer_get_time();
    buffered_stop(&s);
    assert(!pthread_join(worker,NULL));
    assert(!foreign_close && !state.buffered_task_handle && !state.buffered_recv_buffer);
    assert(state.buffered_listen_socket==-1 && state.buffered_client_socket==-1);
    assert(esp_timer_get_time()-before<750000);
    assert(fcntl(pairfd[0],F_GETFD)==-1 && errno==EBADF);
    close(pairfd[1]);
  }
  puts("PASS 16 TCP stops, idle/partial reads, split packet spanning two timeouts, one owner");
}
