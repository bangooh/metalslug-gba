#include "object_scene.h"
#include "tile_video.h"
#include "source_visit_inline.h"
#include "play_world.h"
#include "scene_runtime.h"
#include "session.h"
#include "display_scale.h"
#include "../m1_native/runtime.h"
#include "../generated/player-programs.h"
#include "../generated/approved-player-data.h"
#include <stddef.h>
_Static_assert(sizeof(struct NativeObjectScene)<53248,"captured OBJ frame RAM budget");
_Static_assert(offsetof(struct NativeEntity,payload)==0,"owner lookup layout");
static int fail(struct NativeObjectScene*s,unsigned fault){
 if(s&&!s->fault)s->fault=fault;return 0;
}
static struct NativeEntity*owner(struct NativeObjectScene*s,struct Animation*a){
 struct NativePlayWorld*w=s->world;
 if(a==&w->slug.actor.animation){
  unsigned i=w->slug.actor.hit.id;if(i>=ENTITY_CAPACITY)return 0;
  struct NativeEntity*e=&w->entities.nodes[i];
  return e->active&&e->kind==ENTITY_SLUG&&e->payload.slug==&w->slug?e:0;
 }
 uintptr_t base=(uintptr_t)w->entities.nodes,at=(uintptr_t)a;
 if((at&3)||at<base||at-base>sizeof(w->entities.nodes)-sizeof(struct NativeEntity))return 0;
 /* Bounds first; never read the trailing index outside the pool. Validate
  * the slot identity before treating an arbitrary Animation as an entity. */
 struct NativeEntity*e=(struct NativeEntity*)at;
 unsigned index=e->index;if(index>=ENTITY_CAPACITY||&w->entities.nodes[index]!=e)return 0;
 if(!e->active||e->deleting)return 0;
 /* Boss explosions and fragments share the enemy actor layout.
  * Validate their owner directly instead of dispatching the union twice. */
 if(e->kind==ENTITY_ENEMY)return a==&e->payload.enemy.actor.animation?e:0;
 if(e->kind==ENTITY_PLAYER&&a==&e->payload.player.actor.animation)return e;
 if(e->kind==ENTITY_PLAYER_ARM&&a==&e->payload.arm.animation)return e;
 struct WeaponActor*q=entity_weapon_actor(e);return q&&a==&q->animation?e:0;
}
struct Count {struct NativeObjectScene*s;unsigned forced,admitted,reflection,part;};
#if defined(__arm__)
__attribute__((section(".iwram.gameplay"),noinline,long_call))
#endif
static int count_part(void*ctx,unsigned map,const struct NativeObjectPlacement*p){
 struct Count*c=ctx;struct NativeSourceStripBudget*q=&c->s->strips;
 unsigned before=q->records,keys=q->keys;
 int n=native_source_strips_map(q,map,p,c->forced);if(n<0)return 0;c->admitted+=n;
 if(!c->reflection||(c->part&1)){
  if(c->s->part_count<NATIVE_PART_CACHE_LIMIT){
   unsigned strips=before<380&&keys<210&&q->records<380?q->records-before:65535;
   c->s->parts[c->s->part_count++]=(struct NativeCapturedPart){map,p->x,p->y,(~p->order)>>16,strips,p->flip,0};
  }
 }
 c->part++;return 1;
}
/* Omitted sparse decorations still consume exact source strips, because
 * gameplay spawn admission reads that budget. Do not build discarded parts. */
static int count_only(void*ctx,unsigned map,const struct NativeObjectPlacement*p){
 struct Count*c=ctx;
 int n=native_source_strips_map(&c->s->strips,map,p,c->forced);
 if(n<0)return 0;c->admitted+=n;return 1;
}
static int reset(void*ctx,const struct SceneSpritePools*p){
 struct NativeObjectScene*s=ctx;if(!s||s->fault||!p||!p->valid)return 0;
 native_source_strips_begin(&s->strips);s->part_count=s->count=s->submitted_maps=0;s->budget_ready=0;s->latched_valid=0;
 /*5A88A clears previous free counts, not to the new pool capacity. */
 s->world->weapons.sprite_budget=(struct WeaponSpriteBudget){0,p->lower_end,p->upper_begin,1};
 return 1;
}
static int begin(void*ctx){
 struct NativeObjectScene*s=ctx;
 if(!s||s->fault||s->collecting)return 0;
 s->part_count=s->count=s->submitted_maps=0;s->collecting=1;s->resolved=0;
 native_source_strips_begin(&s->strips);return 1;
}
static inline __attribute__((always_inline)) int draw_body(void*ctx,struct Animation*a,enum AnimationDrawMode mode){
 struct NativeObjectScene*s=ctx;
 if(!s||s->fault||!s->collecting)return fail(s,NOS_STATE);
 if((unsigned)mode>AN_OUTPUT_PROJECTED_FORCED)return fail(s,NOS_DRAWING);
 struct NativeEntity*e=owner(s,a);if(!e)return fail(s,NOS_OWNER);
 struct NativePlayWorld*w=s->world;struct PlayerTransform*t;
 uint8_t *movement,*display,damage,hit,collision=0,hit_palette,flags=0;
 unsigned fixed=65535;uint16_t source;struct NativeSourceDrawPose pose={.zoom_x=255,.zoom_y=255,.direct=mode!=AN_OUTPUT_SCRIPT};
 if(e->kind==ENTITY_PLAYER||e->kind==ENTITY_PLAYER_ARM){
  struct PlayerActionLayer*q=e->kind==ENTITY_PLAYER?&e->payload.player.actor:&e->payload.arm;
  t=&q->transform;source=q->palette;movement=&q->movement_flags;display=&q->display_flags;
  damage=q->damage_timer;hit=q->hit.type_flags;collision=q->hit.flags;hit_palette=q->hit_palette;
 }else{
  struct WeaponActor*q=e->kind==ENTITY_ENEMY?&e->payload.enemy.actor:entity_weapon_actor(e);if(!q)return fail(s,NOS_OWNER);
  t=&q->transform;source=q->palette;movement=&q->movement_flags;display=&q->display_flags;
  damage=q->damage_timer;hit=q->hit.type_flags;collision=q->hit.flags;hit_palette=q->hit_palette;
  if(q->fixed_palette)fixed=q->fixed_palette;
  if(e->kind==ENTITY_ENEMY){pose.zoom_x=e->payload.enemy.scale_x;pose.zoom_y=e->payload.enemy.scale_y;flags=e->payload.enemy.private_palette_flags;}
  else if(e->kind==ENTITY_ITEM){pose.zoom_x=e->payload.item.scale_x;pose.zoom_y=e->payload.item.scale_y;}
  else if(e->kind==ENTITY_INTERACTION){pose.zoom_x=e->payload.interaction.scale_x;pose.zoom_y=e->payload.interaction.scale_y;}
  else if(e->kind==ENTITY_SLUG){pose.zoom_x=w->slug.scale_x_y>>8;pose.zoom_y=w->slug.scale_x_y;}
 }
 /* An unallocated source14 word is FFFF; 5AA4E LSL.W #8 selects
  * physical paletteFF. Sensor4F46A deliberately never allocates a palette. */
 if(source==65535&&fixed==65535)fixed=255;
 int ordinary=mode==AN_OUTPUT_SCRIPT&&!(a->drawing_flags&1);
 if(ordinary&&(damage&1)&&!native_source_blink(a,damage,hit,w->weapons.frame_phase,movement))return 1;
 if(ordinary){
  if((*movement&129)&&!(collision&1)&&hit_palette){fixed=hit_palette;*movement|=128;}
  /*2F84A reads the Slug status8D.bit2, independently of collision13.*/
  if(e->kind==ENTITY_SLUG&&(w->weapons.frame_phase&16)&&(hit&1)&&(w->slug.status_flags&4)){
   if(!hit_palette)return fail(s,NOS_PALETTE);fixed=hit_palette;
  }
  /* DRAW clears the one-shot character selector. Character-specific parts
   * were resolved by the offline player graph compiler. */
  *display&=(uint8_t)~32;
 }
 /* Inline the word-wrapped source anchor in the mission overlay. */
 pose.x=(int16_t)(uint16_t)((t->x>>8)-w->weapons.camera_x);
 pose.y=(int16_t)(uint16_t)((pose.direct?496:497)-(transform_y_up(t)+w->weapons.camera_y));
 pose.priority=t->priority;pose.flip=t->facing;pose.display_flags=*display;pose.sequence=s->submitted_maps;
 if((mode==AN_OUTPUT_PROJECTED||mode==AN_OUTPUT_PROJECTED_FORCED)&&(*display&4)){
  if(!s->config.projection_valid)return fail(s,NOS_CAMERA);
  native_source_project(&pose,s->config.pivot_x,s->config.pivot_y);
 }
 if(w->weapons.scene_number==0){
  if(!w->weapons.secondary_view_valid)return fail(s,NOS_CAMERA);
  if(w->weapons.secondary_x_offset<=0x780){
   uint8_t raw;
   if(!w->terrain.cell||!w->terrain.cell(w->terrain.map,(int16_t)(t->x>>8),
    (int16_t)(512-transform_y_up(t)-8),&raw))return fail(s,NOS_CAMERA);
   native_source_reflection(&pose,0,w->weapons.secondary_x_offset,w->weapons.secondary_y_offset,raw);
  }
 }
 unsigned forced=mode==AN_OUTPUT_DIRECT_FORCED||mode==AN_OUTPUT_PROJECTED_FORCED||
  (mode==AN_OUTPUT_SCRIPT&&(*display&64));
 const struct NativeDrawing*drawing;if(!native_drawing_resolve(a,&drawing))return fail(s,NOS_DRAWING);
 unsigned first=s->part_count;
 uint16_t count;struct Count counter={s,forced,0,pose.reflection,0};
 unsigned hidden_sparse=(e->cosmetic&ENTITY_COSMETIC_SPARSE)&&(e->index&3);
 if(hidden_sparse){
  if(!native_source_visit_inline(drawing,a->drawing_flags,&pose,count_only,&counter,&count))return fail(s,NOS_DRAWING);
 }else if(!native_source_visit_inline(drawing,a->drawing_flags,&pose,count_part,&counter,&count))return fail(s,NOS_DRAWING);
 s->submitted_maps+=count;
 if(!counter.admitted){s->part_count=first;return 1;}
 /* Keep original simulation/RNG/lifetimes and source strip accounting.
  * Only one in four cosmetic actors is captured, stable for its lifetime. */
 if(hidden_sparse){s->part_count=first;return 1;}
 if(s->count>=NATIVE_DRAW_CAPTURE_LIMIT)return fail(s,NOS_QUEUE);
 struct NativeObjectDraw*d=&s->draws[s->count];
 unsigned parts=count/(pose.reflection?2:1);
 int cached=!pose.reflection&&parts<=NATIVE_PART_CACHE_LIMIT-first;
 if(!cached)s->part_count=first;
 /* perf: field stores instead of a zeroed compound literal (memset+copy of
  * the whole draw); palette binding is resolved below. */
 d->drawing=drawing;d->source_drawing=a->drawing;d->last_draw_cursor=a->last_draw_cursor;
 d->drawing_flags=a->drawing_flags;d->part_first=cached?first:255;d->part_count=cached?parts:0;d->cosmetic=e->cosmetic;d->pose=pose;
 d->player_owner=0;d->approved_frame=65535;d->forced_pool=forced;d->player_layer=0;d->approved_skip=0;d->palette_protected=0;
 /* Preserve water reflection; reflected actors use the complete source visitor. */
 /* Layer 3 stores a signed presentation offset in the existing player
  * union fields, avoiding any growth of the 210-entry capture buffer. */
 if(e->kind==ENTITY_ITEM&&e->payload.item.score_spacing_x){d->player_layer=3;d->player_owner=(uint16_t)(int16_t)e->payload.item.score_spacing_x;}
 d->palette_protected=e->kind==ENTITY_PLAYER||e->kind==ENTITY_PLAYER_ARM||e->kind==ENTITY_PROJECTILE||e->kind==ENTITY_SLUG||e->kind==ENTITY_SLUG_AUX||e->kind==ENTITY_ITEM||e->kind==ENTITY_INTERACTION;
 if(a->drawing_program==&player_animation_program&&e->kind==ENTITY_PLAYER&&e->payload.player.character==0){d->player_owner=e->index;d->player_layer=1;}
 if(a->drawing_program==&player_animation_program&&e->kind==ENTITY_PLAYER_ARM){struct NativeEntity*parent=entity_get(&w->entities,e->parent);if(parent&&parent->kind==ENTITY_PLAYER&&parent->payload.player.character==0){d->player_owner=parent->index;d->player_layer=2;}}
 /* Fixed slots are always resolved after the fade step. Capture the
  * binding now and copy its colors once at end(). Private palettes
  * still need the immutable snapshot across deletion or rebinding. */
 if(fixed!=65535){
  if(!native_palette_slot(s->palettes,fixed))return fail(s,NOS_PALETTE);
  d->palette.owner=entity_ref(e);d->palette.fixed=1;
  d->palette.slot=fixed;d->palette.state.valid=1;
 }else if(!native_palette_capture(s->palettes,entity_ref(e),source,flags,fixed,&d->palette))return fail(s,NOS_PALETTE);
 s->count++;return 1;
}
/* v170: native missions run a copy of the hot draw path from the .m1hot
 * IWRAM overlay; other scenes (legacy/opening overlays) use the ROM copy. */
#if defined(__arm__)
__attribute__((section(".m1hot.objdraw"),noinline,long_call)) static int draw_m1(void*ctx,struct Animation*a,enum AnimationDrawMode mode){return draw_body(ctx,a,mode);}
#endif
static int draw(void*ctx,struct Animation*a,enum AnimationDrawMode mode){
#if defined(__arm__)
 if(m1_overlay_kind==1)return draw_m1(ctx,a,mode);
#endif
 return draw_body(ctx,a,mode);
}
static int end(void*ctx){
 struct NativeObjectScene*s=ctx;if(!s||s->fault||!s->collecting)return fail(s,NOS_STATE);
 for(unsigned i=0;i<s->count;i++)if(!native_palette_resolve_capture(s->palettes,&s->draws[i].palette))return fail(s,NOS_PALETTE);
 s->collecting=0;s->resolved=1;return 1;
}
static void approved(struct NativeObjectScene*s){
 for(unsigned i=0;i<s->count;i++){
  struct NativeObjectDraw*a=&s->draws[i];if(a->player_layer!=2)continue;
  for(unsigned frame=0;frame<35;frame++){
   const struct NativeApprovedPlayer*r=&native_approved_players[frame];
   if(a->source_drawing!=r->upper||a->last_draw_cursor!=r->cursor)continue;
   for(unsigned j=0;j<s->count;j++){
    struct NativeObjectDraw*b=&s->draws[j];
    if(b->player_layer!=1||b->player_owner!=a->player_owner||b->approved_frame!=65535||b->source_drawing!=r->lower)continue;
    if(a->pose.x!=b->pose.x||a->pose.y!=b->pose.y-r->offset_y||a->pose.flip!=b->pose.flip||a->pose.reflection!=b->pose.reflection||a->pose.reflection_y!=b->pose.reflection_y||a->forced_pool!=b->forced_pool)continue;
    unsigned color;for(color=0;color<16;color++)if(a->palette.state.colors[color]!=b->palette.state.colors[color])break;
    if(color<16)continue;
    b->approved_frame=frame;a->approved_skip=1;break;
   }
  }
 }
}
/* Budget probe for the non-dense M6 recovery attempt. No palette
 * assignment, OAM generation, layer callbacks or source pool publication.
 * Unsupported inputs always fall back to the ordinary attempt. */

#ifdef ROM_GRAPHICS
#include "../generated/rom-count.h"
#include "../generated/scaled-drawing-data.h"
extern const struct NativeScaledChunk rom_chunks[];
#endif
struct TileProbe {
 struct NativeObjectFrame*f;
 struct NativeSourceStripBudget budget;
 const struct NativeObjectDraw*d;
 int gx,gy,bias_x,bias_y;
 unsigned strips,player_seen,single_count,skip,upper;
 const uint8_t*single[12];
 /* Difference array, modulo 65536. At 128 entries the largest
  * possible prefix sum is 128 * (10 + 2 * 128), below 65536. */
 uint16_t band[161];
 unsigned visible;
};
static int probe_part(void*ctx,unsigned map,const struct NativeObjectPlacement*p){
 struct TileProbe*q=ctx;
 const struct NativeObjectDraw*d=q->d;
 int ok=q->strips==65535?native_source_strips_map(&q->budget,map,p,d->forced_pool):
    native_source_strips_cached(&q->budget,q->strips,d->forced_pool);
 if(ok<0)return 0;
 if(!ok||d->approved_skip||(d->cosmetic&q->skip))return 1;
 if(p->x< -4096||p->x>4096||p->y< -4096||p->y>4096)return 0;
 int sx=native_scale75(p->x+q->gx)+q->bias_x;
 int sy=native_scale75(p->y+q->gy)+q->bias_y;
 if(d->player_layer==3){sx+=(int16_t)d->player_owner;if(sx< -8192||sx>8192)return 0;}
 unsigned zx=p->zoom_x<2?256:p->zoom_x+1u,zy=p->zoom_y<2?256:p->zoom_y+1u;
 int affine=zx!=256||zy!=256;
 int dbl=affine&&(((p->flip&1)&&zx==256)||((p->flip&2)&&zy==256));
 const struct NativeScaledMap*m=native_scaled_zoom_map(map,p->zoom_x,p->zoom_y);
 if(!m)return 0;
 int player=d->approved_frame!=65535;
 if(player&&(affine||d->approved_frame>=35||p->zoom_x<2||p->zoom_y<2))return 0;
 unsigned chunks=player?1:m->count;
#ifdef ROM_GRAPHICS
 if(!player&&m->first_chunk+chunks>ROM_CHUNKS)return 0;
#endif
 for(unsigned i=0;i<chunks;i++){
  const struct NativeScaledChunk body={0,-32,-56,64,64,0,3};
#ifdef ROM_GRAPHICS
  const struct NativeScaledChunk*c=player?&body:&rom_chunks[m->first_chunk+i];
#else
  const struct NativeScaledChunk*c=player?&body:native_scaled_chunk(m->first_chunk+i);
  if(!c)return 0;
#endif
  int w=c->width,h=c->height;
  /* Sliced affine textures may overlap. Decline to predict them. */
  if(dbl&&h==64)return 0;
  {
   int dx=c->x,dy=c->y,bw=w,bh=h;
   if(affine){
    dx=(p->flip&1)?-dx-w/2-1:dx+w/2;
    dy=(p->flip&2)?-dy-h/2-1:dy+h/2;
    if(dbl){bw*=2;bh*=2;}
    dx=(dx*(int)zx>>8)-bw/2;dy=(dy*(int)zy>>8)-bh/2;
   }else{
    if(p->flip&1)dx=-dx-w;
    if(p->flip&2)dy=-dy-h;
   }
   int x=sx+dx,y=sy+dy;
   if(x>=240||y>=160||x+bw<=0||y+bh<=0)continue;
   /* Clip exactly as the normal OAM path. A shared tile still
    * incurs a separate scanline cost for each visible instance. */
   unsigned top=y<0?0:(unsigned)y,end=y+bh>160?160:(unsigned)(y+bh);
   unsigned cost=affine?10+bw*2:bw;
   q->band[top]+=cost;q->band[end]-=cost;
   q->visible++;
   if(q->upper)continue;
#ifdef ROM_GRAPHICS
   if(!player&&(c->byte_offset>NATIVE_SCALED_PIXEL_BYTES||
      (unsigned)(w*h/2)>NATIVE_SCALED_PIXEL_BYTES-c->byte_offset))return 0;
   const uint8_t*src=player?native_approved_player_pixels+2048*d->approved_frame:native_scaled_sprite_pixels+c->byte_offset;
#else
   const uint8_t*src=player?native_approved_player_pixels+2048*d->approved_frame:native_scaled_pixels(c);
   if(!src)return 0;
#endif
   /* Count a lower bound. Single tiles can alias, and several player
    * poses share pixels. All other spans are verified by the builder. */
   unsigned n=w*h/64;
   if(n==1){
    if(q->single_count<12)q->single[q->single_count++]=src;
    continue;
   }
   if(player&&q->player_seen)continue;
   if(player)q->player_seen=1;
   struct NativeObjectFrame*f=q->f;
   uintptr_t key=(uintptr_t)src;
   unsigned slot=((key>>5)^(key>>13)^n)&255;
   while(f->scratch.uploads[slot]){
    if(f->uploads[f->scratch.uploads[slot]-1].pixels==src)break;
    slot=(slot+1)&255;
   }
   if(f->scratch.uploads[slot])continue;
   if(n>(unsigned)(f->tile_budget-f->tile_count)){f->fault=NOBJ_TILES;return 0;}
   if(f->upload_count>=NATIVE_OBJ_LIMIT)return 0;
   f->scratch.uploads[slot]=f->upload_count+1;
   f->uploads[f->upload_count++]=(struct NativeObjectUpload){src,slot,n};
   f->tile_count+=n;
  }
 }
 return 1;
}
static __attribute__((noinline)) int same_tile(const uint8_t*a,const uint8_t*b){
 if(a==b)return 1;
 for(unsigned j=0;j<32;j++)if(a[j]!=b[j])return 0;
 return 1;
}
static int tile_shortage(struct NativeObjectScene*s,unsigned skip,unsigned upper){
 struct NativeObjectFrame*f=&s->frame;
 if(s->fault||f->fault||s->collecting||!s->resolved||f->dense_layout)return 0;
 struct TileProbe q={.f=f,.skip=skip,.upper=upper,.visible=f->count};
 if(upper){
  /* Include the already-materialized FIX prefix in the visible line costs. */
  static const uint8_t dim[3][4][2]={{{8,8},{16,16},{32,32},{64,64}},{{16,8},{32,8},{32,16},{64,32}},{{8,16},{8,32},{16,32},{32,64}}};
  for(unsigned i=0;i<f->count;i++){
   unsigned a=f->objects[i].attr0,y=a&255;
   if(y>=160||a>>14>=3||(a&768))continue;
   const uint8_t*d=dim[a>>14][f->objects[i].attr1>>14];
   q.band[y]+=d[0];if(y+d[1]<160)q.band[y+d[1]]-=d[0];
  }
 }
#ifndef NATIVE_SCREEN_ROUNDING
 if(m1_overlay_kind==1&&s->world->scene_runtime){
  const struct SceneMapPlane*g=&s->world->scene_runtime->maps.planes[0];
  q.gx=(int16_t)(g->x>>16);q.gy=(int16_t)(g->y>>16);
 }
#endif
 q.bias_x=native_scale75(-q.gx);
 q.bias_y=native_scale75(-q.gy)-NATIVE_CROP_TOP;
 unsigned fixed=f->upload_count,fixed_tiles=f->tile_count;
 f->tile_count=0; /* FIX pixels can alias. Count them last. */
 for(unsigned i=0;i<s->count;i++){
  const struct NativeObjectDraw*d=&s->draws[i];q.d=d;
  if(d->part_first==255){
   uint16_t n;q.strips=65535;
   if(!native_source_visit_resolved(d->drawing,d->drawing_flags,&d->pose,probe_part,&q,&n))return f->fault==NOBJ_TILES;
  }else for(unsigned j=0;j<d->part_count;j++){
   const struct NativeCapturedPart*c=&s->parts[d->part_first+j];
   struct NativeObjectPlacement p={.x=c->x,.y=c->y,.flip=c->flip,.zoom_x=d->pose.zoom_x,.zoom_y=d->pose.zoom_y};
   q.strips=c->strips;
   if(!probe_part(&q,c->map,&p))return f->fault==NOBJ_TILES;
  }
 }
 if(!s->world->session||s->world->session->state!=SESSION_FINAL){
  if(q.visible>NATIVE_OBJ_LIMIT)return 1;
  uint16_t used=0;
  for(unsigned y=0;y<160;y++){
   used+=q.band[y];
   if(used>1210){
    for(unsigned i=0;i<s->count;i++)if(s->draws[i].cosmetic)return 1;
    break;
   }
  }
 }
 if(upper)return 0;
 /* The builder proves regular multi-tile spans disjoint. Count
  * single tiles only when they could change the decision, and only
  * once per exact value, excluding any alias with the FIX prefix. */
 if(f->tile_count+fixed_tiles+q.single_count<=f->tile_budget)return 0;
 for(unsigned i=0;i<q.single_count;i++){
  const uint8_t*src=q.single[i];unsigned j=0;
  for(;j<i;j++)if(same_tile(src,q.single[j]))break;
  if(j<i)continue;
  for(j=0;j<fixed;j++)if(f->uploads[j].count==1&&same_tile(src,f->uploads[j].pixels))break;
  if(j==fixed)f->tile_count++;
 }
 return f->tile_count>f->tile_budget||
        (f->tile_count+fixed_tiles>f->tile_budget&&native_probe_fix_tiles(f,fixed));
}
struct Emit {struct NativeObjectScene*scene;struct NativeSourceStripBudget*budget;struct NativeObjectDraw*draw;uint8_t forced,skip_cosmetics;uint8_t phase_x,phase_y,pool_priority;};
/* A captured part already has a private, mutable placement. Only the
 * source visitor callback needs to copy its borrowed placement. */
static inline __attribute__((always_inline)) int submit_part(struct Emit*c,unsigned map,struct NativeObjectPlacement*p){

#ifndef NATIVE_SCREEN_ROUNDING
 /* World-locked 75% rounding (missions). Source sprite positions are screen
  * coordinates (world - ground scroll). floor(3*screen/4) rounds them
  * independently of the ground BG, which scrolls by ceil(3*scroll/4), so a
  * world-fixed sprite drifted 1px against the background in 3 of every 4
  * scroll phases. Round in world space, then subtract the BG's own scroll:
  * sprites then step together with the ground layer. */
 if(((-(unsigned)p->x)&3u)<c->phase_x)p->x--;
 if(((-(unsigned)p->y)&3u)<c->phase_y)p->y--;
#endif
 if(c->draw->player_layer==3){
  int pixel=native_screen_x(p->x)+(int16_t)c->draw->player_owner;
  /* Invert floor(3*x/4) exactly, including negative screen coordinates. */
  int n=pixel*4;p->x=n>=0?(int)(((unsigned)n+2u)*43691u>>17):-(int)(((unsigned)-n)*43691u>>17);
 }
 if(c->pool_priority)p->priority=c->pool_priority;
 else if(!c->scene->config.layer(c->scene->config.context,(uint16_t)((~p->order)>>16),c->forced,&p->priority)||p->priority>3)return fail(c->scene,NOS_LAYER);
 /* Only final results borrow affine BG2/3. Tutorial scene13 and the tiny
  * zoom variants retain their original OBJ path and strip accounting. */
 if(map==5026&&c->scene->world->session&&c->scene->world->session->state==SESSION_FINAL&&p->zoom_x>=2&&p->zoom_y>=2)return 1;
 c->scene->frame.palette_exact=c->draw->palette_protected;
 if(c->draw->approved_frame!=65535){if(!native_object_approved(&c->scene->frame,native_approved_player_pixels+2048*c->draw->approved_frame,p))return fail(c->scene,NOS_HARDWARE);}
 else if(!native_object_map(&c->scene->frame,map,p))return fail(c->scene,NOS_HARDWARE);
 c->scene->frame.palette_exact=0;
 return 1;
}
static int emit(void*ctx,unsigned map,const struct NativeObjectPlacement*p){
 struct Emit*c=ctx;
 int admitted=native_source_strips_map(c->budget,map,p,c->forced);
 if(admitted<0)return fail(c->scene,NOS_QUEUE);if(!admitted)return 1;
 if(c->draw->approved_skip||(c->skip_cosmetics&c->draw->cosmetic))return 1;
 struct NativeObjectPlacement place=*p;
 return submit_part(c,map,&place);
}
/* Cached strips were validated when the drawing was captured. Keep the
 * queue's record, key and empty-map checks in their original order. */
static inline __attribute__((always_inline)) int admit_cached(struct NativeSourceStripBudget*q,unsigned n,unsigned forced){
 if(q->fault)return -1;
 if(q->records>=380){q->record_drops++;return 0;}
 if(q->keys>=210){q->key_drops++;return 0;}
 if(!n){q->empty_maps++;return 0;}
 if(n>380u-q->records)n=380u-q->records;
 q->records+=n;q->strips[forced!=0]+=n;q->keys++;
 return 1;
}
#include "tutorial_pad.inc"
/* Six immutable tile blocks. Only the two upper corners change with input.
 * The four directions and AB chord follow the tutorial script, not live keys. */
static int tutorial_pad(struct NativeObjectFrame*f,unsigned held){
 unsigned bank=f->palette_count;
 unsigned left=held&PB_UP?6:held&PB_DOWN?7:held&PB_LEFT?8:held&PB_RIGHT?9:0;
 unsigned right=held&PB_GRENADE?13:held&PB_JUMP?(held&PB_FIRE?12:11):held&PB_FIRE?10:2;
 for(unsigned i=0;i<6;i++){
  unsigned id=i==0?left:i==2?right:i;
  if(!native_object_raw_fixed(f,(uint8_t*)pad_tiles[id],72+32*(i%3),108+32*(i/3),32,32,pad_colors,bank))return 0;
 }
 return 1;
}
/* The regular fallback drops FIX only after both HUD layouts fail.
 * Reuse the immutable actor prefix at that same transition. Decline if
 * a prefix actor aliases a HUD bank/span or if compaction changed it. */
struct FixPrefix {unsigned entries,uploads,tiles;};
static __attribute__((noinline)) int detach_fix(struct NativeObjectFrame*f,struct FixPrefix fix){
 if(!fix.entries||!fix.tiles||fix.entries>f->count||fix.uploads>f->upload_count||
    fix.tiles>f->tile_count||f->tile_compactions||f->palette_merges||f->palette_spills)return 0;
 for(unsigned j=fix.entries;j<f->count;j++){
  unsigned attr=f->objects[j].attr2;
  if(!(attr>>12)||(attr&1023)<fix.tiles)return 0;
 }
 for(unsigned j=fix.uploads;j<f->upload_count;j++)
  if(f->uploads[j].tile<fix.tiles)return 0;
 f->count-=fix.entries;f->upload_count-=fix.uploads;f->tile_count-=fix.tiles;
 for(unsigned j=0;j<f->count;j++){
  f->objects[j]=f->objects[j+fix.entries];
  f->objects[j].attr2-=fix.tiles;
 }
 for(unsigned j=0;j<256;j++)f->scratch.uploads[j]=0;
 for(unsigned j=0;j<f->upload_count;j++){
  struct NativeObjectUpload*u=&f->uploads[j];
  *u=f->uploads[j+fix.uploads];u->tile-=fix.tiles;
  uintptr_t key=(uintptr_t)u->pixels;
  unsigned slot=((key>>5)^(key>>13)^u->count)&255;
  while(f->scratch.uploads[slot])slot=(slot+1)&255;
  f->scratch.uploads[slot]=j+1;
 }
 f->palette_used[0]=0;f->palette_protected&=~1u;
 for(unsigned i=0;i<16;i++)f->scratch.palettes[i].valid=0;
 f->mutable_generation=0;f->compact_clean=0;
 native_object_palette_touch();
 return 1;
}
/* Diagnostic counters are independent of simulation and link state. */
static volatile unsigned tile_probes,tile_skips;
int native_object_scene_try(struct NativeObjectScene*s,int skip_cosmetics,int check){
 if(!s||s->fault||s->collecting||!s->resolved)return fail(s,NOS_STATE);
 if(s->world->scene_runtime&&s->world->scene_runtime->program==9&&
    !tutorial_pad(&s->frame,s->world->raw_inputs[0].held))return fail(s,NOS_HARDWARE);
 approved(s);
 if(check&&(skip_cosmetics==1||check>=3)&&s->world->weapons.scene_number==5){
  struct NativeObjectFrame*f=&s->frame;
  unsigned prefix=f->upload_count,tiles=f->tile_count;
  tile_probes++;
  if(tile_shortage(s,skip_cosmetics,check>=5)){tile_skips++;return -1;}
  /* Undo only appended hash entries. The prefix, OAM and palettes
   * were left intact, so FIX does not have to be prepared twice. */
  /* Probe entries use their unused tile field as a hash undo log. */
  for(unsigned i=prefix;i<f->upload_count;i++)f->scratch.uploads[f->uploads[i].tile]=0;
  f->upload_count=prefix;f->tile_count=tiles;
 }
 s->cosmetic_omitted=0;
 /* Pressure retries must allocate immutable player/projectile colors first.
  * Source strip admission and final front-to-back ordering remain unchanged. */
 if(skip_cosmetics&&s->world->weapons.scene_number==5)for(unsigned i=0;i<s->count;i++){
  struct NativeObjectDraw*d=&s->draws[i];
  if(d->palette_protected&&!d->approved_skip&&!(skip_cosmetics&d->cosmetic))
   if(!native_object_reserve_exact_palette(&s->frame,d->palette.state.colors))return fail(s,NOS_HARDWARE);
 }

 struct NativeSourceStripBudget budget;native_source_strips_begin(&budget);
 /* A compact M6 attempt may diverge only at a late structural map.
  * Preserve the already rendered bridge, FIX and protected palettes.
  * Save before the entire draw, including its source-strip accounting. */
 void *saved=0;unsigned start=0,omitted=0;
 struct NativeSourceStripBudget prior={0};
 int can_save=check==2&&skip_cosmetics==3;
 unsigned replay=0;
 struct FixPrefix fix={s->frame.count,s->frame.upload_count,s->frame.tile_count};
 /* Both scroll residues and the native layer policy are constant
  * during placement, including a tail replay. Keep custom callbacks. */
 unsigned px=0,py=0,native_pool=0;
#ifndef NATIVE_SCREEN_ROUNDING
 if(m1_overlay_kind==1&&s->world->scene_runtime){
  const struct SceneMapPlane*g=&s->world->scene_runtime->maps.planes[0];
  px=(g->x>>16)&3;py=(g->y>>16)&3;
 }
#endif
 if(s->config.layer==native_tile_video_object_layer){
  const struct NativeTileVideo*v=s->config.context;
  native_pool=v&&!v->fault&&v->world&&v->world->video.pools.valid;
 }
resume:
 for(unsigned i=start;i<s->count;i++){
  struct NativeObjectDraw*d=&s->draws[i];struct Emit ctx={s,&budget,d,d->forced_pool,skip_cosmetics,px,py,native_pool?(d->forced_pool?1:2):0};uint16_t count;
  if(can_save&&s->frame.dense_layout==5&&d->part_first!=255&&
     (s->frame.tile_count>=740||s->frame.count>=76)){
   for(unsigned j=0;j<d->part_count;j++)if(s->parts[d->part_first+j].map==9100||s->parts[d->part_first+j].map==374){
    can_save=0;saved=native_object_tail_save(&s->frame);
    start=i;prior=budget;omitted=s->cosmetic_omitted;break;
   }
  }
  if(skip_cosmetics&d->cosmetic)s->cosmetic_omitted++;
  d->pose.palette=d->palette.state.colors;
  if(d->part_first!=255){
   /* An omitted captured draw still spends the exact original strip
    * budget, but needs no placement structures or per-part callbacks. */
   if(d->approved_skip||(skip_cosmetics&d->cosmetic)){
    for(unsigned j=0;j<d->part_count;j++){
     const struct NativeCapturedPart*c=&s->parts[d->part_first+j];
     /* Saturated captures must retraverse the map on every retry. */
     if(c->strips==65535){
      struct NativeObjectPlacement place={.x=c->x,.y=c->y,.flip=c->flip,
       .zoom_x=d->pose.zoom_x,.zoom_y=d->pose.zoom_y};
      if(native_source_strips_map(&budget,c->map,&place,d->forced_pool)<0){
       fail(s,NOS_QUEUE);goto rejected;
      }
     }else if(admit_cached(&budget,c->strips,d->forced_pool)<0){
      fail(s,NOS_QUEUE);goto rejected;
     }
    }
    continue;
   }
   for(unsigned j=0;j<d->part_count;j++){
    const struct NativeCapturedPart*c=&s->parts[d->part_first+j];
    struct NativeObjectPlacement place={.x=c->x,.y=c->y,.order=~(((uint32_t)c->priority<<16)|(d->pose.sequence+j)),
     .palette=d->pose.palette,.flip=c->flip,.priority=d->pose.gba_priority,.zoom_x=d->pose.zoom_x,.zoom_y=d->pose.zoom_y};
    int admitted=c->strips==65535?native_source_strips_map(&budget,c->map,&place,ctx.forced):
       admit_cached(&budget,c->strips,ctx.forced);
    if(admitted<0){fail(s,NOS_QUEUE);goto rejected;}
    if(admitted&&!submit_part(&ctx,c->map,&place))goto rejected;
   }
  }else if(!native_source_visit_resolved(d->drawing,d->drawing_flags,&d->pose,emit,&ctx,&count))goto rejected;
 }
 /* Approximate palettes must use the full reference allocator. */
 if(replay>=2&&(s->frame.palette_merges||s->frame.palette_spills)){
  s->frame.fault=NOBJ_PALETTES;s->frame.dense_layout=3;
  return fail(s,NOS_HARDWARE);
 }
 s->budget_ready=s->world->video.pools.valid;
 if(s->budget_ready){
  s->staged_pools=s->world->video.pools;
  if(!native_source_strips_free(&s->strips,&s->staged_pools,s->staged_free))return fail(s,NOS_QUEUE);
 }
 return 1;
rejected:
 /* Replay in exactly the original order: dense 3 with HUD, dense 3
  * without HUD, then compact 5 only after OAM exhaustion. */
 if(saved&&s->fault==NOS_HARDWARE&&replay<3){
  unsigned why=s->frame.fault;
  if((why==NOBJ_CAPACITY||(why==NOBJ_TILES&&replay<2))&&
     native_object_tail_restore(&s->frame,saved)){
   replay++;
   if(replay>=2&&!detach_fix(&s->frame,fix)){
    s->frame.fault=why;
    return 0;
   }
   if(replay==3)s->frame.dense_layout=5;
   budget=prior;s->fault=0;s->cosmetic_omitted=omitted;
   goto resume;
  }
 }
 if(replay>=2)s->frame.dense_layout=3;
 return fail(s,NOS_DRAWING);
}
int native_object_scene_append_budgeted(struct NativeObjectScene*s,int skip_cosmetics){
 return native_object_scene_try(s,skip_cosmetics,0);
}
int native_object_scene_append(struct NativeObjectScene*s){return native_object_scene_append_budgeted(s,0);}
int native_object_scene_stage(struct NativeObjectScene*s){
 if(!s)return 0;native_object_begin(&s->frame,s->config.tile_budget);
 return native_object_scene_append(s);
}
int native_object_scene_prepare(struct NativeObjectScene*s){
 if(!native_object_scene_stage(s))return 0;
 if(!native_object_finish(&s->frame))return fail(s,NOS_HARDWARE);return 1;
}
int native_object_scene_commit(struct NativeObjectScene*s){
 if(!s||s->fault||!native_object_commit(&s->frame))return fail(s,NOS_HARDWARE);
 if(s->budget_ready){s->latched_budget[0]=s->staged_free[0];s->latched_budget[1]=s->staged_pools.lower_end;s->latched_budget[2]=s->staged_pools.upper_begin;s->latched_valid=1;}
 return 1;
}
void native_object_scene_latch(struct NativeObjectScene*s){
 if(!s||!s->latched_valid)return;
 s->world->weapons.sprite_budget=(struct WeaponSpriteBudget){s->latched_budget[0],s->latched_budget[1],s->latched_budget[2],1};s->latched_valid=0;
}
int native_object_scene_attach(struct NativeObjectScene*s,struct NativePlayWorld*w,struct NativePaletteWorld*p,const struct NativeObjectSceneConfig*c){
 if(!s||!w||!p||!c||w->fault||p->fault||p->world!=w||w->drawing_output||
  w->video.palette_context!=p||w->video.palette_frame!=native_palette_frame||!c->layer||
  !c->tile_budget||c->tile_budget>NATIVE_OBJ_TILE_LIMIT)return 0;
 *s=(struct NativeObjectScene){.world=w,.palettes=p,.config=*c,.resolved=1};
 s->output=(struct AnimationOutput){s,begin,draw,end};w->drawing_output=&s->output;
 w->video.sprite_context=s;w->video.sprite_reset=reset;
 return native_object_scene_prepare(s);
}
