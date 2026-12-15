#include <assert.h>
#include <stdio.h>
#include "session_internal.h"
static uint16_t cells[1280];static unsigned writes;
int session_fail(struct NativePlayWorld*w){w->fault=1;return 0;}
int result_rect(struct WeaponWorld*w,uint16_t at,uint16_t tile,unsigned width,unsigned height,int atlas){
 (void)w;(void)atlas;assert(height==1);for(unsigned i=0;i<width;i++){assert(at+32*i<1280);cells[at+32*i]=tile;writes++;}return 1;
}
int main(void){
 static struct NativePlayWorld w;struct NativeSession s={.state=SESSION_PLAY};w.session=&s;
 w.results.live_active[0]=w.results.live_active[1]=1;w.video.hud_bottom_row=28;
 s.config.difficulty=3;s.auto_fire[0].enabled=1;assert(native_session_autofire_hud(&w));
 const char*label="Auto fire ";for(unsigned i=0;i<10;i++)assert(cells[0x7c + 32*i]==(0x2300|(unsigned)label[i]));
 unsigned n=writes;assert(native_session_autofire_hud(&w));assert(writes==n+20);
 cells[0x7c]=0x2320;assert(native_session_autofire_hud(&w));assert(cells[0x7c]==0x2341);
 s.auto_fire[1].enabled=1;assert(native_session_autofire_hud(&w));
 for(unsigned i=0;i<10;i++)assert(cells[0x37c + 32*i]==(0x2300|(unsigned)label[i]));
 s.auto_fire[0].enabled=0;assert(native_session_autofire_hud(&w));
 for(unsigned i=0;i<10;i++)assert(cells[0x7c + 32*i]==(0x2300|(unsigned)"LEVEL-4   "[i]));
 s.config.difficulty=7;assert(native_session_autofire_hud(&w));assert(cells[0x7c + 32*6]==0x2338);
 w.interactions.demo_mode=1;assert(native_session_autofire_hud(&w));assert(cells[0x7c]==0x2320);
 w.interactions.demo_mode=0;
 s.auto_fire_hud=255;assert(native_session_autofire_hud(&w));assert(cells[0x37c]==0x2341);
 w.results.live_active[1]=0;assert(native_session_autofire_hud(&w));assert(cells[0x37c]==0x2320);
 w.results.live_active[1]=1;assert(native_session_autofire_hud(&w));assert(cells[0x37c]==0x2341);
 s.state=SESSION_ENDING;assert(native_session_autofire_hud(&w));assert(cells[0x37c]==0x2320);
 puts("HUD text/position/clear/dirty/2P/scene checks passed");
}
