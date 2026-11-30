#include <assert.h>
#include <stdio.h>
#include "native_autofire.h"
int main(void){
 struct NativeAutofire p[2]={{0}};
 const unsigned B=2,L=1u<<9;
 /* Default manual fire, rising L only, independent player switches. */
 assert(native_autofire_actions(&p[0],PB_FIRE,0,1)==0);
 native_autofire_update(&p[0],L,1);assert(p[0].enabled&&!p[1].enabled);
 for(unsigned i=0;i<120;i++){
  native_autofire_update(&p[0],L|B,1);assert(p[0].enabled);
  assert(native_autofire_actions(&p[0],PB_FIRE,0,1)==((i%15==0||i%15==8)?PB_FIRE:0));
 }
 assert(native_autofire_actions(&p[0],0,0,1)==0);
 native_autofire_update(&p[0],B,1);
 assert(native_autofire_actions(&p[0],PB_FIRE|PB_JUMP|PB_GRENADE,PB_JUMP,1)==(PB_FIRE|PB_JUMP));
 assert(native_autofire_actions(&p[0],PB_FIRE,0,0)==0);
 native_autofire_update(&p[0],0,1);native_autofire_update(&p[0],L,1);
 assert(!p[0].enabled&&native_autofire_actions(&p[0],PB_FIRE,0,1)==0);
 assert(native_autofire_actions(&p[0],PB_FIRE,PB_FIRE,1)==PB_FIRE);
 /* A held L from a menu/pause must not become a new gameplay press. */
 native_autofire_update(&p[1],L,0);native_autofire_update(&p[1],L,1);assert(!p[1].enabled);
 native_autofire_update(&p[1],0,1);native_autofire_update(&p[1],L,1);assert(p[1].enabled&&!p[0].enabled);
 puts("Auto-fire toggle/hold/release/pause/player-isolation checks passed");
}
