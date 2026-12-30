#include "bosses.h"
struct FxStep {uint16_t drawing,cursor,next;uint8_t delay,flags;};
static const struct FxStep steps[]={
#include "../generated/fx-steps.inc"
};
int boss_fx_animate(struct WeaponWorld*w,struct NativeEntity*e){
 struct Animation*a=&e->payload.enemy.actor.animation;
 if(a->fault||a->cursor>=sizeof(steps)/sizeof(*steps))return boss_animate(w,e,0);
 const struct FxStep*s=&steps[a->cursor];
 const unsigned flags=s->flags;
 if(!(flags&128))return boss_animate(w,e,0);
 /* A held DRAW already publishes this pose. Refresh every field on
  * transitions, including the first draw after animation_begin. */
 unsigned cursor=a->cursor;
 a->complete=0;
 if(cursor!=a->last_draw_cursor&&a->pose!=255)a->pose++;
 if(!a->delay)a->delay=s->delay;
 if(cursor!=s->cursor||cursor!=a->last_draw_cursor||
    a->drawing_program!=&boss_program||a->drawing!=s->drawing||
    a->drawing_flags!=(flags&1)){
  a->cursor=a->last_draw_cursor=s->cursor;
  a->drawing_program=&boss_program;a->drawing=s->drawing;a->drawing_flags=flags&1;
 }
 if(!animation_output_draw(a)){enemy_fault(w);return 0;}
 if(!a->delay){a->complete=1;return 1;}
 if(a->freeze&&!(flags&1))return 0;
 if(!--a->delay){if(flags&2){a->complete=1;return 1;}a->cursor=s->next;}
 return 0;
}
