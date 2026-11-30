#ifndef NATIVE_AUTOFIRE_H
#define NATIVE_AUTOFIRE_H
#include <stdint.h>
#include "player_rules.h"
/* Stored with the session so link join snapshots preserve both toggles. */
struct NativeAutofire { uint8_t enabled,l_held,phase; };
static inline void native_autofire_update(struct NativeAutofire*s,uint16_t keys,int allowed){
 unsigned down=!!(keys&(1u<<9));
 if(allowed&&down&&!s->l_held)s->enabled^=1;
 s->l_held=(uint8_t)down;
 /* Alternate eight/seven logical ticks per tap (4 taps/sec at 30 Hz).
  * Advance once for both player and raw/Slug inputs, never on WAIT. */
 if(allowed&&s->enabled&&(keys&2))s->phase=s->phase==14?0:s->phase+1;
 else s->phase=0;
}
static inline uint8_t native_autofire_actions(const struct NativeAutofire*s,uint8_t held,uint8_t edges,int allowed){
 /* Keep held input intact for HMG, aim, jumps and Slug combinations.
  * Weapon animations/ammunition/projectile limits still govern firing. */
 return edges|((allowed&&s->enabled&&(s->phase==1||s->phase==9))?held&PB_FIRE:0);
}
#endif
