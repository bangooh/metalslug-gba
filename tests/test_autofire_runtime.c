#include <assert.h>
#include <stdio.h>
#include "native_runtime.h"
static struct NativeSessionInput last;
static unsigned frames,draws;
int native_session_frame(struct NativeSession*s,struct NativePlayWorld*w,const struct NativeSessionInput*in){
 last=*in;frames++;if(!s->paused)w->ticks++;return 1;
}
int native_session_autofire_hud(struct NativePlayWorld*w){(void)w;draws++;return 1;}
static int prepare(void*p,struct NativePlayWorld*w){(void)p;(void)w;return 1;}
static int commit(void*p,struct NativePlayWorld*w){(void)p;(void)w;return 1;}
static void step(struct NativeRuntime*r,unsigned p0,unsigned p1){
 uint16_t keys[2]={(uint16_t)p0,(uint16_t)p1};r->ready=1;r->vblanks=2;
 assert(native_runtime_pump(r,keys,0)!=NATIVE_FRAME_ERROR);
}
int main(void){
 static struct NativePlayWorld w;struct NativeSession s={.state=SESSION_PLAY};
 struct NativeRuntime r={.world=&w,.session=&s,.services={.commit=commit,.prepare=prepare}};
 w.session=&s;w.results.live_active[0]=w.results.live_active[1]=1;source_input_reset(&r.input);
 step(&r,2,0);assert(last.player[0].actions&PB_FIRE);
 step(&r,2,0);assert(!(last.player[0].actions&PB_FIRE));
 step(&r,514,0);assert(s.auto_fire[0].enabled);assert(last.player[0].actions&PB_FIRE);
 assert(last.raw_player[0].actions&PB_FIRE);assert(!(last.edges[0]&PB_FIRE));
 step(&r,514,0);assert(s.auto_fire[0].enabled&&last.player[0].actions&PB_FIRE);
 step(&r,0,0);assert(!(last.player[0].actions&PB_FIRE));
 step(&r,514,514);assert(!s.auto_fire[0].enabled&&s.auto_fire[1].enabled);
 step(&r,2,2);assert(!(last.player[0].actions&PB_FIRE));assert(last.player[1].actions&PB_FIRE);
 s.paused=1;step(&r,2,514);assert(s.auto_fire[1].enabled&&!(last.player[1].actions&PB_FIRE));
 s.paused=0;step(&r,2,514);assert(s.auto_fire[1].enabled);
 /* Waiting for VBlank must not consume or repeatedly toggle L. */
 r.ready=0;r.vblanks=0;uint16_t keys[2]={512,0};unsigned before=frames;
 for(unsigned i=0;i<20;i++)assert(native_runtime_pump(&r,keys,0)==NATIVE_FRAME_WAIT);
 assert(frames==before&&!s.auto_fire[0].enabled);
 step(&r,512,0);assert(s.auto_fire[0].enabled);assert(draws==frames);
 puts("Runtime manual/auto/raw-edge/pause/2P/WAIT checks passed");
}
