#include "native_link.h"
#include "radio_packet.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void transfer(struct NativeLink*a,struct NativeLink*b){
 uint16_t p[64],chunks[11][8],q[64];unsigned j=0,n=native_link_packet(a,p),k=0;
 struct RadioRx r={0};
 do{assert(k<11);radio_pack(p,n,&j,chunks[k++]);}while(j);
 /* Drop the first fragment, duplicate the others, then resend. */
 for(unsigned i=k-1;i;i--){
  assert(!radio_unpack(&r,chunks[i],q));assert(!radio_unpack(&r,chunks[i],q));
 }
 assert(radio_unpack(&r,chunks[0],q)==n&&!memcmp(p,q,n*2));
 assert(native_link_receive(b,q,n));
}
int main(void){
 struct NativeLink a,b;struct NativeLinkConfig cfg;
 struct NativeSessionConfig s={.initial_players=3,.initial_lives=3,.difficulty=5};
 struct SourceRng rng={0};
 assert(native_link_config(&cfg,&s,&rng,7));
 assert(native_link_init(&a,0,&cfg));cfg.epoch++;
 assert(native_link_init(&b,1,&cfg));
 transfer(&a,&b);transfer(&b,&a);assert(a.agreed&&b.agreed&&b.config.epoch==7);
 a.control=NLCTRL_NEW;transfer(&a,&b);assert(b.peer_control==NLCTRL_NEW);
 b.control=NLCTRL_DONE;transfer(&b,&a);assert(a.peer_control==NLCTRL_DONE);
 assert(native_link_start(&a));transfer(&a,&b);assert(b.peer_running&&native_link_start(&b));
 for(unsigned i=0;i<2048;i++){
  struct NativeLinkInput x={.keys=i&1023,.checksum=i},y={.keys=(i+5)&1023,.checksum=i},o[2];
  assert(native_link_offer(&a,&x)&&native_link_offer(&b,&y));
  transfer(&a,&b);transfer(&b,&a);transfer(&a,&b);
  assert(native_link_take(&a,o)==1&&o[1].keys==y.keys);
  assert(native_link_take(&b,o)==1&&o[0].keys==x.keys);
 }
 struct RadioRx r={0};uint16_t invalid[8]={0xd3af},out[64];
 assert(!radio_unpack(&r,invalid,out));
 puts("RFU packet test passed, 2048 frames");
}
