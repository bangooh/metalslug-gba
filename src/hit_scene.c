#include "hit_scene.h"
static int fail(struct HitScene*s,unsigned reason){if(!s->fault)s->fault=(uint8_t)reason;return 0;}
static int resolve(struct HitScene*s,struct NativeEntity*e,struct HitTarget*t){
 if(e->kind==ENTITY_PLAYER||e->kind==ENTITY_PLAYER_ARM){
  struct PlayerActionLayer*a=e->kind==ENTITY_PLAYER?&e->payload.player.actor:&e->payload.arm;
  a->hit.x=(int16_t)(a->transform.x>>8);a->hit.y=transform_y_up(&a->transform);a->hit.flip=a->transform.facing;
  *t=(struct HitTarget){.actor=&a->hit,.defenses=a->defense,.count=a->defense?1:0};return 1;
 }
 if(e->kind==ENTITY_PROJECTILE||e->kind==ENTITY_EFFECT||e->kind==ENTITY_SLUG||e->kind==ENTITY_SLUG_AUX||e->kind==ENTITY_ITEM||e->kind==ENTITY_INTERACTION||e->kind==ENTITY_ENEMY){
  struct WeaponActor*a=entity_weapon_actor(e);if(!a)return fail(s,6);
  a->hit.x=(int16_t)(a->transform.x>>8);a->hit.y=transform_y_up(&a->transform);a->hit.flip=a->transform.facing;
  *t=(struct HitTarget){.actor=&a->hit,.defenses=a->defense,.count=a->defense_count};return 1;
 }
 t->actor=0;t->defenses=0;t->count=0;
 /* Terrain followers and mission-event controllers carry scheduler state,
  * never an actor defense record. They can be descendants of enemy groups. */
 if(e->kind==ENTITY_GROUP||e->kind==ENTITY_TERRAIN_CONTACT||e->kind==ENTITY_MISSION)return 1;
 return s->resolve&&s->resolve(s->world,e,t)?1:fail(s,1);
}
static int target(struct HitScene*s,struct NativeEntity*e,struct HitActor*a,const struct HitAttack*attack,struct HitActor**selected){
 if(!e||(a->flags&2))return 1;
 /* Pure FX have no defense. Avoid actor resolution/coordinate writes for
  * every bullet, while allowing an explicitly rebound defense normally. */
 if((e->processing&ENTITY_PROCESS_FX)&&e->kind==ENTITY_ENEMY&&
    (!e->payload.enemy.actor.defense||!e->payload.enemy.actor.defense_count))return 1;
 struct HitTarget t;if(!resolve(s,e,&t))return 0;
 if(!t.actor||!t.defenses||!t.count)return 1;
 enum HitResult result=hit_pair(a,attack,t.actor,t.defenses,t.count,s->damage,s->world);
 if(result!=HIT_MISS&&selected)*selected=t.actor;
 return 1;
}
static int fixed(struct HitScene*s,struct EntityRef ref,struct HitActor*a,const struct HitAttack*attack,struct HitActor**selected){
 return target(s,entity_get(s->entities,ref),a,attack,selected);
}
/* Same signed 16-bit endpoints as hit_pair. Only reject a single
 * defense, before entering the full damage/filter path. */
struct AttackSpan {int16_t lo,hi;};
static inline struct AttackSpan attack_span(const struct HitActor*a,const struct HitAttack*h){
 int lo=h->rect.left,hi=h->rect.right;
 if(!h->shape)hi=lo;
 else if(a->flip&1){int t=lo;lo=-hi;hi=-t;}
 return (struct AttackSpan){(int16_t)(a->x+lo),(int16_t)(a->x+hi)};
}
static inline int outside(struct AttackSpan span,const struct HitActor*b,const struct HitRect*r){
 int left=(b->flip&1)?-r->right:r->left;
 int right=(b->flip&1)?-r->left:r->right;
 return (int16_t)(b->x+left)>span.hi||
        span.lo>(int16_t)(b->x+right);
}
/* Eight 32-pixel X cells hashed modulo 256 pixels. Wrapped, oversized or
 * reversed ranges conservatively occupy all bins. All overlaps still use
 * hit_pair, with the original order and inclusive signed 16-bit endpoints. */
static inline unsigned x_cells(int lo,int hi){
 unsigned cell=(unsigned)(lo>>5)&7;
 if((lo>>5)==(hi>>5))return 1u<<cell;
 if((lo>>5)+1==(hi>>5))return (1u<<cell)|(1u<<((cell+1)&7));
 return 255;
}
static unsigned defense_cells(const struct WeaponActor*q){
 if(q->defense_count!=1)return 255;
 const struct HitRect*r=&q->defense->rect;
 int l=q->hit.flip&1?-r->right:r->left,h=q->hit.flip&1?-r->left:r->right;
 return x_cells((int16_t)(q->hit.x+l),(int16_t)(q->hit.x+h));
}
_Static_assert(ENTITY_CAPACITY<=256,"compact defender index");
/* Runs in resident fast RAM in all presentations, outside the overlays. */
#if defined(__arm__)
__attribute__((section(".iwram.gameplay"),noinline,long_call))
#endif
static int descendants(struct HitScene*s,struct EntityRef ref,struct HitActor*a,const struct HitAttack*attack,struct HitActor**selected){
 /* $028930 gates only groups 3/4. Attack header byte 6 bypasses the gate. */
 if(!attack->offscreen){
  int16_t x=(int16_t)(a->x-s->camera_x),y=(int16_t)(a->y+s->camera_y);
  if(x<0||x>321||y<255||y>496)return 1;
 }
 if(a->flags&2)return 1;
 struct NativeEntity*root=entity_get(s->entities,ref);if(!root)return fail(s,2);
 unsigned index=root->next;
 /* Reuse the attack bounds only between callbacks. */
 struct AttackSpan span=attack_span(a,attack);
 /* Keep a single base and depth through runs of misses. Damage handlers
  * and fallback resolvers may change the list, so reload after either. */
 struct NativeEntity*nodes=s->entities->nodes;
 unsigned depth=root->depth;
 struct EntityPool*p=s->entities;
 /* Only use a completed miss, after every actor position was published.
  * For a potential hit, resume at the first candidate in source order.
  * Never retain a partial list across a callback or projectile movement. */
 struct NativeEntity*tail=0;unsigned cells=0;
 if(attack->group==3&&p->shot_sweep){
  if(p->shot_sweep==2){
   if(!(x_cells(span.lo,span.hi)&p->shot_cells))return 1;
   index=root->next_defender;
   while(index){
    struct NativeEntity*e=&nodes[index];struct WeaponActor*q=(struct WeaponActor*)&e->payload;
    if(q->defense_count!=1||!outside(span,&q->hit,&q->defense->rect)){
     /* X overlap alone does not invalidate a list. A miss after
      * filtering or testing Y never invokes the damage callback. */
     uint16_t generation=e->generation;
     p->shot_sweep=1;
     enum HitResult result=hit_pair(a,attack,&q->hit,q->defense,q->defense_count,s->damage,s->world);
     if(result!=HIT_MISS){
      if(selected)*selected=&q->hit;
      if(a->flags&2)return 1;
      if(e->generation!=generation||!e->active)return fail(s,4);
      nodes=s->entities->nodes;depth=root->depth;
      span=attack_span(a,attack);index=e->next;
      break;
     }
     p->shot_sweep=2;
    }
    index=e->next_defender;
   }
   if(!index)return 1;
  }else tail=root;
 }
 for(unsigned budget=0;index;budget++){
  struct NativeEntity*e=&nodes[index];
#if defined(__thumb__) && defined(__GNUC__)
  /* Thumb-1 otherwise repeatedly expands index * sizeof(NativeEntity). */
  __asm__("" : "+r"(e));
#endif
  if(e->depth<=depth)break;
  if(budget>=ENTITY_CAPACITY)return fail(s,3);
  unsigned kind=e->kind;
  if(kind>=ENTITY_PROJECTILE&&kind<=ENTITY_ENEMY&&kind!=ENTITY_SLUG){
   /* All inline weapon actors share the same prefix. Do not elide
    * position publication for unarmed actors except inert enemy FX. */
   struct WeaponActor*q=(struct WeaponActor*)&e->payload;
   const struct HitDefense*d=q->defense;
   unsigned count=q->defense_count;
   if(kind==ENTITY_ENEMY&&(e->processing&ENTITY_PROCESS_FX)&&(!d||!count))goto advance;
   q->hit.x=(int16_t)(q->transform.x>>8);
   q->hit.y=transform_y_up(&q->transform);q->hit.flip=q->transform.facing;
   if(kind==ENTITY_PROJECTILE)tail=0;
   if(!d||!count||(q->hit.flags&8)){
    if(a==&q->hit)span=attack_span(a,attack);
    goto advance;
   }
   if(tail){
    tail->next_defender=(uint8_t)index;tail=e;
    if(cells!=255)cells|=defense_cells(q);
   }
   if(a==&q->hit){span=attack_span(a,attack);goto advance;}
   if(count==1&&outside(span,&q->hit,&d->rect))goto advance;
   uint16_t generation=e->generation;
   enum HitResult hit=hit_pair(a,attack,&q->hit,d,count,s->damage,s->world);
   if(hit==HIT_MISS)goto advance;
   tail=0;if(selected)*selected=&q->hit;
   if(a->flags&2)return 1;
   if(e->generation!=generation)return fail(s,4);
  }else if(kind==ENTITY_GROUP||kind==ENTITY_TERRAIN_CONTACT||kind==ENTITY_MISSION){
   goto advance;
  }else{
   uint16_t generation=e->generation;
   tail=0;if(!target(s,e,a,attack,selected))return 0;
   if(a->flags&2)return 1;
   if(e->generation!=generation)return fail(s,4);
  }
  nodes=s->entities->nodes;depth=root->depth;
  span=attack_span(a,attack);
advance:
  if(!e->active)return fail(s,4);
  index=e->next;
 }
 if(tail&&p->shot_sweep==1){
  tail->next_defender=0;p->shot_cells=(uint8_t)cells;p->shot_sweep=2;
 }
 return 1;
}
int hit_scene_attack(struct HitScene*s,struct HitActor*a,const struct HitAttack*attack,struct HitActor**selected){
 if(s->fault||!s->entities)return 0;
 if(attack->kind>34||(attack->shape!=0&&attack->shape!=4))return fail(s,5);
 s->last_player=255;if(selected)*selected=0;
 switch(attack->group){
  case 0:
   if(!fixed(s,s->players[0],a,attack,selected)||!fixed(s,s->players[1],a,attack,selected))return 0;
   return fixed(s,s->slug,a,attack,selected);
  case 1:case 2:{
   unsigned player=attack->group-1;
   if(!fixed(s,s->players[player],a,attack,selected))return 0;
   unsigned contact=a->events&2;
   if(!fixed(s,s->slug,a,attack,selected))return 0;
   s->last_player=contact?(uint8_t)player:255;return 1;
  }
  case 3:return descendants(s,s->enemy_group,a,attack,selected);
  case 4:return descendants(s,s->projectile_group,a,attack,selected);
  default:return fail(s,5);
 }
}
