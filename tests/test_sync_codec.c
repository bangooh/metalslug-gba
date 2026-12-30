#include "native_snapshot.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static uint16_t raw[262144],copy[262144];
static void roundtrip(unsigned words,unsigned cap,unsigned mode){
 struct NativeSnapshotRange in[12],out[12];
 unsigned at=0;
 for(unsigned i=0;i<12;i++){
  unsigned n=i==11?words-at:(unsigned)rand()%((words-at)/3+1);
  in[i]=(struct NativeSnapshotRange){raw+at,n*2};
  out[i]=(struct NativeSnapshotRange){copy+at,n*2};at+=n;
 }
 for(unsigned i=0;i<words;i++){
  raw[i]=mode==0?0:mode==1?rand():mode==2?i%256:mode==3&&i>68000?raw[i-68000]:i%750<620?0:rand()%37;
  copy[i]=0xdead;
 }
 struct NativeSnapshot a,b;uint32_t dictionary[1024];struct NativeSnapshotEncoder e;
 assert(native_snapshot_init(&a,in,12)&&native_snapshot_init(&b,out,12));
 native_snapshot_encoder(&e,&a,dictionary);
 while(b.position<words){
  uint16_t block[109];unsigned n=native_snapshot_encode(&e,block,cap);
  assert(n&&n<=cap&&native_snapshot_decode(&b,block,n));
  assert(b.position==e.state.position);
 }
 assert(!memcmp(raw,copy,words*2)&&native_snapshot_hash(&a)==b.hash);
}
int main(void){
 srand(941);
 for(unsigned m=0;m<5;m++)for(unsigned i=0;i<20;i++){
  unsigned n=i==0?262144:i==1?71882:1+rand()%145000;
  roundtrip(n,29,m);roundtrip(n,109,m);
 }
 struct NativeSnapshot s;struct NativeSnapshotRange r={copy,20};
 assert(native_snapshot_init(&s,&r,1));
 uint16_t bad[]={0x4000,1};
 assert(!native_snapshot_decode(&s,bad,1)&&!native_snapshot_decode(&s,bad,2));
 bad[0]=0x6000;assert(!native_snapshot_decode(&s,bad,2));
 bad[0]=0xbfff;assert(!native_snapshot_decode(&s,bad,1));
 puts("PASS 200 snapshot round trips and malformed blocks");
}
