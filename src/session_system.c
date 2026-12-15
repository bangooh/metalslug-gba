#include "session_internal.h"
#include "../generated/runtime-data.h"
static uint16_t hud_position(const struct NativePlayWorld*w,uint16_t at){
 /* Only the lower credits/LEVEL row moves. Pause remains on source row28;
  * world geometry, ordinary FIX art and every other text row stay source-based. */
 unsigned row=w->video.hud_bottom_row;
 return row&&row<32&&(at&31)==29?(uint16_t)((at&~31u)|row):at;
}
static int bytes(struct NativePlayWorld*w,uint16_t at,const uint8_t*p,unsigned n){
 at=hud_position(w,at);
 for(unsigned i=0;i<n;i++)if(!result_rect(&w->weapons,at+32*i,0x2300|p[i],1,1,0))return session_fail(w);return 1;
}
static int blank(struct NativePlayWorld*w,uint16_t at,unsigned n){return result_rect(&w->weapons,hud_position(w,at),0x2320,n,1,0);}
/*52050/5223A. Keep source layout/flags, but clear both gameplay credit
 * labels. The shared balance still controls join/continue eligibility. */
int session_hud_global(struct NativePlayWorld*w){
 struct NativeSession*s=w->session;unsigned options=s->config.hud_options;
 s->auto_fire_hud=255; /* The global row may erase the status labels. */
 if(!s->config.arcade_mode||!(options&2)){
  if(s->hud_flags&2){if(!blank(w,0x1d,16)||!blank(w,0x2fd,17))return session_fail(w);s->hud_flags&=(uint8_t)~3;}
  else if(s->hud_flags&1){
   if(!blank(w,0x1d,3)||!blank(w,0x19d,4)||!blank(w,0x2fd,4)||!blank(w,0x49d,4))return session_fail(w);
   if(!blank(w,0x7d,10)||!blank(w,0x37d,10))return session_fail(w);
  }
 }
 if(s->config.arcade_mode&&!(options&1)){
  if(s->hud_flags&8){if(!blank(w,0x21d,8))return session_fail(w);s->hud_flags&=(uint8_t)~12;}
  else if(s->hud_flags&4){uint8_t rank=0x31+s->config.difficulty;
   if(!bytes(w,0x21d,runtime_level,6)||!bytes(w,0x2dd,&rank,1))return 0;
  }
 }
 return 1;
}
/*13C3C: home pause gates the ENTIRE logical frame, not player motion.
 * Input/repeat and VBlank audio still run. First entry draws next opportunity. */
int session_pause(struct NativePlayWorld*w,uint8_t edge){
 struct NativeSession*s=w->session;struct SourceAudioQueue*q=&w->scene_runtime->audio;
 if(s->config.arcade_mode||!s->pause_allowed)return 1;
 unsigned mask=(w->results.live_active[0]==1?2:0)|(w->results.live_active[1]==1?8:0);
 if(!s->paused){if(edge&mask){s->paused=1;s->pause_blink=0;source_audio_game_command(q,0x10e0);}return 1;}
 if(edge&mask){
  s->paused=0;if(!bytes(w,0x25c,runtime_pause_blank,5))return 0;
  source_audio_stop_command(q,0x10e0);source_audio_game_command(q,0x10e1);return 1;
 }
 unsigned phase=s->pause_blink++&31;
 if(!phase)return bytes(w,0x25c,runtime_pause,5);
 if(phase==24)return bytes(w,0x25c,runtime_pause_blank,5);return 1;
}

/* Reuse the former credit cells and their existing GBA bottom-row mapping.
 * Restore active labels after scene text writes; identical tile writes are
 * filtered by the video backend without rebuilding the glyph cache. */
int native_session_autofire_hud(struct NativePlayWorld*w){
 struct NativeSession*s=w->session;unsigned mask=0;
 if(s->state==SESSION_PLAY||s->state==SESSION_FINAL)
  for(unsigned i=0;i<2;i++)if(w->results.live_active[i]==1){
   if(s->auto_fire[i].enabled)mask|=1u<<i;
   else if(!s->config.arcade_mode&&!w->interactions.demo_mode)mask|=4u<<i;
  }
 /* Bits 0–1 track auto fire and 2–3 track the level in the same cells. */
 for(unsigned i=0;i<2;i++)if((mask&(5u<<i))||s->auto_fire_hud==255||((s->auto_fire_hud^mask)&(5u<<i))){
  uint16_t at=i?0x37d:0x7d;
  if(mask&(1u<<i)){static const uint8_t label[]="Auto fire ";if(!bytes(w,at,label,10))return 0;}
  else if(mask&(4u<<i)){
   uint8_t label[]="LEVEL-1   ";label[6]+=(uint8_t)s->config.difficulty;
   if(!bytes(w,at,label,10))return 0;
  }
  else if(!blank(w,at,10))return session_fail(w);
 }
 s->auto_fire_hud=(uint8_t)mask;return 1;
}
