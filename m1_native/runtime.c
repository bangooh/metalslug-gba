#include "../src/fast_bits.h"
#include "runtime.h"
#include "../src/hud_bg.h"
#include "tile_stream.h"
#include "map_view.h"
#include "../src/native_video.h"
#include "../src/play_world.h"
#include "../src/scene_runtime.h"
#include "../generated/m1-assets.h"
#include "../generated/m2-assets.h"
#include "../generated/background-animation158.h"
#include "../generated/background-animation-row-index.h"
#include "../generated/opening-programs.h"
#include "../generated/script151-programs.h"
#include "../generated/village-programs.h"
#include "../generated/boss-programs.h"
/* One renderer, stage-local ROM catalogs. No source-cell composition or
 * palette search is used for either mission at runtime. */
struct StagePatchBinding {const struct SceneTilePatch*source;uint16_t image,patch;};
#include "campaign_bindings.inc"
struct Cartridge {
 const struct M1Image*images;const struct M1Patch*patches;const struct M1Op*ops;
 const uint16_t*maps,*patchmaps,(*transitions)[2],*ids4,*attrs4,*palette4;
 const uint32_t*tiles4;const uint8_t*opacity;
 unsigned first_image,image_count,tile_count;
 const struct StagePatchBinding*bindings;unsigned binding_count;
 const uint32_t*map_rows;const uint16_t*opacity_ids;const uint16_t*palette_bindings;unsigned repeat_x_mask;
};
static const struct Cartridge cartridges[]={
 {m1_images,m1_patches,m1_ops,m1_maps,m1_patchmaps,m1_transitions,m1_ids4,m1_attrs4,m1_palette4,m1_tiles4,m1_opacity,0,15,M1_TILE_COUNT,0,0,0,0,m1_semantic4,0},
 {m2_images,m2_patches,m2_ops,m2_maps,m2_patchmaps,m2_transitions,m2_ids4,m2_attrs4,m2_palette4,m2_tiles4,m2_opacity,15,7,M2_TILE_COUNT,0,0,0,0,0,0},
 {m3_images,m3_patches,m3_ops,m3_maps,m3_patchmaps,m3_transitions,m3_ids4,m3_attrs4,m3_palette4,m3_tiles4,m3_opacity,26,8,M3_TILE_COUNT,campaign3_bindings,sizeof(campaign3_bindings)/sizeof(*campaign3_bindings),m3_map_rows,m3_opacity_ids,m3_semantic4,M3_REPEAT_X_MASK},
 {m4_images,cart_m4_patches,m4_ops,m4_maps,m4_patchmaps,m4_transitions,m4_ids4,m4_attrs4,cart_m4_palette4,m4_tiles4,m4_opacity,21,5,M4_TILE_COUNT,campaign4_bindings,sizeof(campaign4_bindings)/sizeof(*campaign4_bindings),m4_map_rows,m4_opacity_ids,m4_semantic4,0},
 {m5_images,m5_patches,m5_ops,m5_maps,m5_patchmaps,m5_transitions,m5_ids4,m5_attrs4,m5_palette4,m5_tiles4,m5_opacity,34,1,M5_TILE_COUNT,campaign5_bindings,sizeof(campaign5_bindings)/sizeof(*campaign5_bindings),m5_map_rows,m5_opacity_ids,m5_semantic4,0},
 {m6_images,m6_patches,m6_ops,m6_maps,m6_patchmaps,m6_transitions,m6_ids4,m6_attrs4,m6_palette4,m6_tiles4,m6_opacity,35,8,M6_TILE_COUNT,campaign6_bindings,sizeof(campaign6_bindings)/sizeof(*campaign6_bindings),m6_map_rows,m6_opacity_ids,m6_semantic4,M6_REPEAT_X_MASK}
};
static const struct Cartridge*assets;
const uint16_t*m1_runtime_palette(void){return assets->palette4;}
const uint16_t*m1_runtime_palette_bindings(void){return assets->palette_bindings;}
#ifdef __arm__
#define M1HOT __attribute__((section(".m1hot"),noinline,long_call))
#define M1DMA M1HOT __attribute__((target("arm")))
extern unsigned char __bg_overlay_start[],__bg_legacy_load[],__bg_m1_load[],__bg_legacy_size[],__bg_m1_size[],__opening_load[],__opening_size[];
volatile unsigned char m1_overlay_kind=255;
void m1_runtime_load(unsigned native){
 if(m1_overlay_kind==native)return;
 uint32_t*dst=(uint32_t*)__bg_overlay_start;const uint32_t*src=(const uint32_t*)(native==2?__opening_load:native?__bg_m1_load:__bg_legacy_load);
 unsigned bytes=(uintptr_t)(native==2?__opening_size:native?__bg_m1_size:__bg_legacy_size);
 for(unsigned i=0;i<(bytes+3)/4;i++)dst[i]=src[i];
 __asm__ volatile("":::"memory");m1_overlay_kind=(unsigned char)native;
}
#else
#define M1HOT
#define M1DMA
volatile unsigned char m1_overlay_kind=255;
void m1_runtime_load(unsigned native){(void)native;}
#endif
struct History {uint16_t image,count,patches[192],revision;};
struct State {int16_t stab_x[4],stab_y[4],true_x[4],true_y[4];int8_t dir_x[4],dir_y[4];uint8_t stab_plane[4],stab_valid;struct M1TileStream stream[2];uint8_t groups;uint16_t cleared_image[4];struct M1MapFrame frame;struct History history[4];uint8_t priority[4];int16_t cache_x[4],cache_y[4];uint16_t cache_revision[4],cache_image[4];uint8_t cache_plane[4],cache_valid[4],planned,culling,patched;uint16_t previous_sx[4],previous_sy[4];uint8_t dirty_start[4][32],dirty_end[4][32];uint8_t pool1_scratch,committed_groups,committed,inherited_display;uint8_t animation_phase,animation_layers,animation_last;uint32_t animation_clock;uint16_t staged_frames;uint32_t staged_bytes;
 /* perf: source-tracked plan. live/nz mirror the per-slot on-screen cell
  * counts kept in the (m1-unused) legacy hash; valid after an unculled plan. */
 uint32_t live[2][32];uint16_t nz[2];uint8_t delta_valid,delta_groups,rc_pending,patch_overflow;
 /* Cells changed by patch_cached since the last prepare (world cell coords). */
 uint16_t patch_count;int16_t patch_x[256],patch_y[256];uint8_t patch_layer[256];
 /* Rebuilt alongside the refs. Scratch in the existing legacy tile arena. */
 uint32_t animation_cells[4][21];};
_Static_assert(sizeof(struct State)<=sizeof(((struct NativeBackgroundFrame*)0)->tiles),"M1 replaces legacy pixel staging");
static struct State*state(struct NativeVideo*v){return (struct State*)v->backgrounds.tiles;}
/* Legacy 8bpp cache fields are unused while bg4_replanned (M1..M6). */
_Static_assert(sizeof(((struct NativeBackgroundFrame*)0)->hash)>=2*M1_VRAM_TILES*sizeof(uint16_t),"slot count storage");
_Static_assert(sizeof(((struct NativeBackgroundFrame*)0)->hash_slot)>=2*512,"miss list storage");
static uint16_t(*slot_counts(struct NativeVideo*v))[M1_VRAM_TILES]{return (uint16_t(*)[M1_VRAM_TILES])v->backgrounds.hash;}
static uint16_t*miss_cells(struct NativeVideo*v){return v->backgrounds.hash_slot;}
#include "../src/native_snapshot.h"
unsigned m1_runtime_snapshot(struct NativeVideo*v,struct NativeSnapshotRange*r){
 struct State*s=state(v);r[0]=(struct NativeSnapshotRange){s->history,sizeof(s->history)};
 r[1]=(struct NativeSnapshotRange){s->cleared_image,sizeof(s->cleared_image)};return 2;
}
void m1_runtime_rebuild(struct NativeVideo*v){
 struct State*s=state(v);struct History history[4];uint16_t cleared[4];
 for(unsigned i=0;i<4;i++){history[i]=s->history[i];cleared[i]=s->cleared_image[i];}
 v->backgrounds=(struct NativeBackgroundFrame){0};v->backgrounds.depth4=1;v->bg4_replanned=1;
 m1_runtime_restore(v);m1_stream_init(&s->stream[0],1024);m1_stream_init(&s->stream[1],768);
 for(unsigned i=0;i<4;i++){s->history[i]=history[i];s->cleared_image[i]=cleared[i];
  for(unsigned y=0;y<32;y++)s->dirty_end[i][y]=32;s->frame.dirty_rows[i]=0xffffffffu;}
}
static int floor8(int n){return n>=0?n/8:-((-n+7)/8);}
static __attribute__((unused)) int scale(int n){return n>=0?n*3/4:-((-n*3+3)/4);}
/* Preserve 16.16 parallax fractions until the final 75% pixel conversion.
 * Matches the old ceil(3*x/4) at every integral source coordinate.
 * Split integer/fraction terms avoid overflow across signed16 map wraps. */
static int scroll_x_fixed(uint32_t x){
 int whole=(int16_t)(x>>16);
 unsigned fraction=x&65535;
 return (whole*3+(int)((fraction*3+65535)>>16)+3)>>2;
}

/* v189: layer scroll in 75% pixels (the source plane position, its image
 * origin; Y keeps its fraction like X). */
static void layer_true(struct NativeVideo*v,struct State*s,struct SceneRuntime*r,unsigned p,int*ox,int*oy){
 int sx=scroll_x_fixed(r->maps.planes[p].x),sy=scroll_x_fixed(r->maps.planes[p].y)+16;
 sx+=assets->images[s->history[p].image].origin_x;sy+=assets->images[s->history[p].image].origin_y;
 if(assets->first_image==15&&s->history[p].image==6){
  unsigned generation=v->world->enemies.m5_scene.relink_generation;
  sx+=generation>2?480:generation==2?240:0;
 }
 *ox=sx;*oy=sy;
}
/* v189: parallax step stabilisation (layers that move differently from
 * plane 0, the ground the sprites stand on). Per axis:
 *  - steps follow the ground: while the ground stands still a parallax layer
 *    holds its pixel (corrected only once it is 2 px behind its own value);
 *  - hysteresis: it never steps against its last direction by a single
 *    pixel; a reversal waits until the true value is 2 px away.
 * The shown value stays within 1 px of the true one (2 px at most for one
 * tick), and tiles are planned for the value actually shown. ROM. */
#ifndef GROUND_LOCK
#define GROUND_LOCK 1
#endif
static int sgn(int n){return (n>0)-(n<0);}
static int stabilise(int truth,int prev_truth,int shown,int8_t*dir,int ground_step){
 int err=truth-shown,step=truth-prev_truth;
 if(err==0)return shown;
 if(err<=-3||err>=3){*dir=(int8_t)sgn(err);return truth;}
 if(step==ground_step)goto follow;             /* moving with the ground: no smoothing needed */
 if(ground_step==0){if(err>=2||err<=-2){*dir=(int8_t)sgn(err);return shown+sgn(err);}return shown;}
 if(sgn(err)!=sgn(ground_step)){if(err>=2||err<=-2){*dir=(int8_t)sgn(err);return truth;}return shown;}
 if(*dir&&sgn(err)!=*dir&&err>-2&&err<2)return shown; /* single-pixel reversal: hold */
follow:
 *dir=(int8_t)sgn(err);return truth;
}
static __attribute__((noinline)) void stable_scrolls(struct NativeVideo*v,struct State*s,struct SceneRuntime*r,const unsigned*order,unsigned count,int*out_x,int*out_y){
 int tx[4],ty[4];unsigned ground=4;
 for(unsigned l=0;l<count;l++){layer_true(v,s,r,order[l],&tx[l],&ty[l]);if(order[l]==0)ground=l;}
 int gdx=0,gdy=0,gvalid=ground<4&&(s->stab_valid&(1u<<ground))&&s->stab_plane[ground]==0;
 if(gvalid){gdx=tx[ground]-s->true_x[ground];gdy=ty[ground]-s->true_y[ground];}
 for(unsigned l=0;l<count;l++){
  int valid=(s->stab_valid&(1u<<l))&&s->stab_plane[l]==order[l];
  /* Ground-locked layers: a plane that scrolls at the ground's rate on an
   * axis (same scale, e.g. the M2 boss waterfall) is rounded relative to
   * the ground instead of on its own. Rounded separately, the constant
   * source offset between the two flickered between n and n+1 px with the
   * scroll phase, which shook the layer against the ground; the shown
   * value stays within 1 px of its own true value. */
  int lock_x=0,lock_y=0;
  if(GROUND_LOCK&&l!=ground&&ground<4){
   const struct SceneMapPlane*pl=&r->maps.planes[order[l]],*pg=&r->maps.planes[0];
   /* Same camera scale: the plane is carried by the camera like the ground.
    * Its offset from the ground is taken in whole source pixels, as the
    * Neo Geo shows each plane at its integral position: a quarter-pixel
    * remainder (M1 boss waterfall after some approach paths) otherwise
    * rounded the layer 1 px left and opened a backdrop column beside the
    * boss. */
   if(pl->image!=SCENE_NO_IMAGE&&pl->scale_x==pg->scale_x){
    int d=(int16_t)(pl->x>>16)-(int16_t)(pg->x>>16);
    tx[l]+=scroll_x_fixed(pg->x)+scroll_x_fixed((uint32_t)d<<16)-scroll_x_fixed(pl->x);lock_x=1;
   }
   if(pl->image!=SCENE_NO_IMAGE&&pl->scale_y==pg->scale_y){
    int d=(int16_t)(pl->y>>16)-(int16_t)(pg->y>>16);
    ty[l]+=scroll_x_fixed(pg->y)+scroll_x_fixed((uint32_t)d<<16)-scroll_x_fixed(pl->y);lock_y=1;
   }
  }
  if(l==ground||!gvalid||!valid||gdx<-8||gdx>8||gdy<-8||gdy>8){s->stab_x[l]=(int16_t)tx[l];s->stab_y[l]=(int16_t)ty[l];s->dir_x[l]=s->dir_y[l]=0;}
  else{
   if(lock_x){s->stab_x[l]=(int16_t)tx[l];s->dir_x[l]=0;}
   else s->stab_x[l]=(int16_t)stabilise(tx[l],s->true_x[l],s->stab_x[l],&s->dir_x[l],gdx);
   if(lock_y){s->stab_y[l]=(int16_t)ty[l];s->dir_y[l]=0;}
   else s->stab_y[l]=(int16_t)stabilise(ty[l],s->true_y[l],s->stab_y[l],&s->dir_y[l],gdy);
  }
  s->true_x[l]=(int16_t)tx[l];s->true_y[l]=(int16_t)ty[l];s->stab_plane[l]=(uint8_t)order[l];
  out_x[l]=s->stab_x[l];out_y[l]=s->stab_y[l];
 }
 s->stab_valid=(uint8_t)((1u<<count)-1);
}
/* Preserve the actually displayed tile slots across native mission catalogs.
 * IDs are stage-local, but VRAM addresses survive the catalog reset. */
static void inherit_display(struct State*s,const uint16_t*scroll_x,const uint16_t*scroll_y){
#ifdef __arm__
 const volatile uint16_t*io=(const volatile uint16_t*)0x04000000;
 unsigned control=io[0];if(control&7)return;
 for(unsigned l=0;l<4;l++)if(control&(0x100u<<l)){
  unsigned cfg=io[4+l],block=(cfg>>2)&3;
  if((cfg&0xc080)||((block!=0&&block!=2)&&(l!=3||cfg!=0x1f0c)))return;
 }
 for(unsigned l=0;l<4;l++)if(control&(0x100u<<l)){
  unsigned cfg=io[4+l],block=(cfg>>2)&3,group=block/2;
  const volatile uint16_t*map=(const volatile uint16_t*)(0x06000000+((cfg>>8)&31)*2048);
  /* The previous native scene can display only the unscrolled BG3 HUD.
   * Its character block3 overlaps stream1 at tile512, so retain those
   * physical slots while allowing new world tiles into unused VRAM. */
  unsigned hud=l==3&&cfg==0x1f0c;
  unsigned sx=hud?0:scroll_x[l]>>3,sy=hud?0:scroll_y[l]>>3;
  for(unsigned y=0;y<21;y++)for(unsigned x=0;x<31;x++){
   unsigned slot=(block&1)*512+(map[((sy+y)&31)*32+((sx+x)&31)]&1023);
   if(slot<s->stream[group].capacity)s->stream[group].pinned[slot]=1;
  }
 }
 s->inherited_display=1;
#else
 (void)s;(void)scroll_x;(void)scroll_y;
#endif
}
static void inherit_previous_display(struct State*s,const uint16_t*scroll_x,const uint16_t*scroll_y,unsigned previous_native){
 if(previous_native){inherit_display(s,scroll_x,scroll_y);return;}
#ifdef __arm__
 /* First demo entry starts from the legacy renderer's unscrolled BG3
  * HUD. Its exact layout is shared; other legacy scroll history is not. */
 const volatile uint16_t*io=(const volatile uint16_t*)0x04000000;
 if((io[0]&0x0f07)==0x0800&&io[7]==0x1f0c)inherit_display(s,scroll_x,scroll_y);
#endif
}
static void reset(void*ctx,unsigned program){
 unsigned native=program<=7;
 struct NativeVideo*v=ctx;
 /* v168: simulation may now run while a display list awaits its VBlank
  * transfer. Swapping the cartridge catalog or tile streams under that
  * IRQ reader would corrupt it; scene changes wait for the transfer. */
 while(v->commit_pending&&!v->fault){__asm__ volatile("":::"memory");}
 m1_runtime_load(native);unsigned previous_native=v->bg4_replanned;uint16_t sx[4],sy[4];
 for(unsigned l=0;l<4;l++){sx[l]=state(v)->frame.scroll_x[l];sy[l]=state(v)->frame.scroll_y[l];}
 v->backgrounds=(struct NativeBackgroundFrame){0};v->hud_active=0;v->hud_blocked=0;
 v->bg4_replanned=native;v->world->video.native_maps=native;
 static const uint8_t catalog[8]={0,1,3,2,4,5,1,3};
 assets=&cartridges[native?catalog[program]:0];
 if(v->bg4_replanned){
  struct State*s=state(v);m1_stream_init(&s->stream[0],1024);m1_stream_init(&s->stream[1],768);
  inherit_previous_display(s,sx,sy,previous_native);
  for(unsigned i=0;i<4;i++)s->history[i].image=s->cleared_image[i]=65535;
  for(unsigned i=0;i<4;i++){s->frame.dirty_rows[i]=0xffffffffu;for(unsigned y=0;y<32;y++)s->dirty_end[i][y]=32;}
  v->tiles.source_cells=0;
 }else{v->backgrounds.depth4=1;v->tiles.source_cells=native_background_4(&v->backgrounds)->source_cells;}
}
static struct History*history(struct NativeVideo*v,unsigned plane){
 struct History*h=&state(v)->history[plane];unsigned source=v->world->scene_runtime->maps.planes[plane].image;
 unsigned image=assets->first_image==15?(source==SCENE_M5_RELINK_IMAGE?6:source>=15&&source<=20?source-15:65535):source>=assets->first_image?source-assets->first_image:65535;
 if(source==state(v)->cleared_image[plane])image=65535;
 if(image>=assets->image_count)image=65535;
 if(h->image!=image){if(assets->first_image==15&&image==6)h->count=0;h->image=image;h->revision++;}return h;
}
static int patch_cached(struct NativeVideo*,unsigned,unsigned,unsigned);
static int add_patch(struct NativeVideo*v,unsigned id,unsigned plane){
 struct History*h=history(v,plane);
 if(h->image>=assets->image_count)return 0;
 /* Repeating an id replaces its earlier occurrence, preserving last-write order. */
 unsigned at=0;for(unsigned i=0;i<h->count;i++)if(h->patches[i]!=id)h->patches[at++]=h->patches[i];
 if(at>=192)return 0;h->patches[at++]=id;h->count=at;unsigned previous=h->revision;h->revision++;return patch_cached(v,id,plane,previous);
}
static int patch(void*ctx,const struct SceneTilePatch*p){
 struct NativeVideo*v=ctx;if(!v->bg4_replanned)return 1;
 if(assets->bindings){
  unsigned image=history(v,p->plane)->image;
  for(unsigned i=0;i<assets->binding_count;i++){const struct StagePatchBinding*b=&assets->bindings[i];if(b->image==image&&b->source->cells==p->cells)return add_patch(v,b->patch,p->plane);}
  return 0;
 }
 if(assets->first_image==15){
  for(unsigned i=0;i<32;i++)if(village_patches[i].cells==p->cells)return add_patch(v,i,p->plane);
  for(unsigned i=0;i<8;i++)if(boss2_background[i].tiles==p->cells)return add_patch(v,32+i,p->plane);
  return 0;
 }
 for(unsigned i=0;i<76;i++)if(opening_patches[i].cells==p->cells)return add_patch(v,i,p->plane);
 for(unsigned i=0;i<14;i++)if(script151_patches[i].cells==p->cells)return add_patch(v,76+i,p->plane);
 return 0;
}
static int clear(void*ctx,unsigned plane,int16_t x,int16_t y,uint16_t w,uint16_t h){
 struct NativeVideo*v=ctx;if(!v->bg4_replanned)return 1;
 if(assets->first_image)return 0;
 for(unsigned i=0;i<2;i++){const struct Script151Clear*c=&script151_clear[i];if(c->plane==plane&&c->x==x&&c->y==y&&c->width==w&&c->height==h)return add_patch(v,90+i,plane);}
 return 0;
}
static void clear_plane(void*ctx,unsigned plane){struct NativeVideo*v=ctx;if(v->bg4_replanned&&plane<4){struct State*s=state(v);s->cleared_image[plane]=v->world->scene_runtime->maps.planes[plane].image;s->history[plane].count=0;s->history[plane].revision++;}}
void m1_runtime_attach(struct NativeVideo*v){v->world->video.native_clear_plane=clear_plane;v->world->video.native_context=v;v->world->video.native_reset=reset;v->world->video.native_patch=patch;v->world->video.native_clear=clear;}
void m1_runtime_restore(struct NativeVideo*v){
 static const uint8_t catalog[8]={0,1,3,2,4,5,1,3};
 unsigned program=v->world->scene_runtime->program;
 assets=&cartridges[program<8?catalog[program]:0];m1_runtime_load(v->bg4_replanned);
}
static unsigned transform(unsigned op,unsigned old){
 /* High bit tags a pre-resolved, unconditional M3/M6 tile. */
 if(op&32768u)return op&32767u;
 /* Small transitions encode the exact table offset and length. */
 if(op&16384u){
  const uint16_t(*t)[2]=assets->transitions+(op&8191u);
  if(t[0][0]==old)return t[0][1];
  if((op&8192u)&&t[1][0]==old)return t[1][1];
  return 65535;
 }
 const struct M1Op*p=&assets->ops[op];if(p->replace!=65535)return p->replace;
 unsigned lo=0,hi=p->count;
 while(lo<hi){unsigned mid=(lo+hi)/2,n=assets->transitions[p->offset+mid][0];if(n<old)lo=mid+1;else hi=mid;}
 if(lo==p->count||assets->transitions[p->offset+lo][0]!=old)return 65535;
 return assets->transitions[p->offset+lo][1];
}
/* A terrain write changes only its own cells. Apply it to cached source
 * maps before scrolling; off-screen cells still use the authored history
 * when they enter. Closed ROM transitions include repeated/overlapping writes. */
static int patch_cached(struct NativeVideo*v,unsigned id,unsigned plane,unsigned previous){
 struct State*s=state(v);const struct History*h=&s->history[plane];
 const struct M1Image*m=&assets->images[h->image];const struct M1Patch*p=&assets->patches[id];
 for(unsigned l=0;l<4;l++){
  if(!s->cache_valid[l]||s->cache_plane[l]!=plane||s->cache_image[l]!=h->image||s->cache_revision[l]!=previous)continue;
  int ox=s->cache_x[l],oy=s->cache_y[l];
  int left=p->x>ox?p->x:ox,top=p->y>oy?p->y:oy,right=p->x+p->width,bottom=p->y+p->height;
  if(right>ox+31)right=ox+31;if(bottom>oy+21)bottom=oy+21;
  if(left<0)left=0;if(top<0)top=0;if(right>m->width)right=m->width;if(bottom>m->height)bottom=m->height;
  for(int y=top;y<bottom;y++)for(int x=left;x<right;x++){
   unsigned at=(y-oy)*31+x-ox,op=assets->patchmaps[p->offset+(y-p->y)*p->width+x-p->x];
   unsigned old=v->backgrounds.maps[l][at],value=transform(op,old);if(value>=assets->tile_count)return 0;
   if(value!=old){v->backgrounds.maps[l][at]=value;s->patched|=1u<<l;
    if(s->patch_count<256){unsigned k=s->patch_count++;s->patch_x[k]=(int16_t)x;s->patch_y[k]=(int16_t)y;s->patch_layer[k]=(uint8_t)l;}else s->patch_overflow=1;}
  }
  s->cache_revision[l]=h->revision;
 }
 return 1;
}
static __attribute__((noinline)) /* v170: ROM, cold */ int viewport_region(struct NativeVideo*v,unsigned layer,const struct History*h,int ox,int oy,int rx,int ry,int rw,int rh){
 const struct M1Image*m=&assets->images[h->image];uint16_t*out=v->backgrounds.maps[layer];
 /* Split the visible source span at the repeat boundary only once.
  * A 31-cell viewport can cross the 48-cell repeat seam at most once.
  * Leave terrain patches in world coordinates below. */
 int xx=ox+rx,first=rw,start=0;
 if(assets->repeat_x_mask&(1u<<h->image)){
  start=(m->origin_x+7)/8;
  int phase=(xx-start)%48;if(phase<0)phase+=48;
  xx=start+phase;if(first>48-phase)first=48-phase;
 }
 const uint16_t*maps=assets->maps;const uint32_t*rows=assets->map_rows;
 for(int y=ry;y<ry+rh;y++){
  int yy=oy+y;uint16_t*d=out+y*31+rx;
  if((unsigned)yy>=m->height){for(int i=0;i<rw;i++)d[i]=0;continue;}
  const uint16_t*row=maps+(rows?rows[m->offset+yy]:m->offset+yy*m->width);
  if(rw==1){*d=(unsigned)xx<m->width?row[xx]:0;continue;}
  for(int i=0;i<first;i++)d[i]=(unsigned)(xx+i)<m->width?row[xx+i]:0;
  for(int i=first;i<rw;i++)d[i]=(unsigned)(start+i-first)<m->width?row[start+i-first]:0;
 }
 for(unsigned i=0;i<h->count;i++){
  const struct M1Patch*p=&assets->patches[h->patches[i]];
  int left=p->x>ox+rx?p->x:ox+rx,top=p->y>oy+ry?p->y:oy+ry,right=p->x+p->width,bottom=p->y+p->height;
  if(right>ox+rx+rw)right=ox+rx+rw;if(bottom>oy+ry+rh)bottom=oy+ry+rh;
  if(left<0)left=0;if(top<0)top=0;if(right>m->width)right=m->width;if(bottom>m->height)bottom=m->height;
  for(int y=top;y<bottom;y++)for(int x=left;x<right;x++){
   unsigned at=(y-oy)*31+x-ox,op=assets->patchmaps[p->offset+(y-p->y)*p->width+x-p->x];
   unsigned id=transform(op,out[at]);if(id>=assets->tile_count)return 0;out[at]=id;
  }
 }
 return 1;
}
static int viewport(struct NativeVideo*v,unsigned layer,const struct History*h,int ox,int oy){return viewport_region(v,layer,h,ox,oy,0,0,31,21);}
static __attribute__((noinline)) /* v170: ROM, cold */ int shift_viewport(struct NativeVideo*v,unsigned layer,const struct History*h,int ox,int oy,int dx,int dy){
 if(dx<=-31||dx>=31||dy<=-21||dy>=21)return viewport(v,layer,h,ox,oy);
 uint16_t*map=v->backgrounds.maps[layer];
 /* Every retained cell has the same linear displacement. Move the
  * contiguous span in overlap-safe order. Padding between retained rows
  * lies in the newly exposed strips and is replaced below. */
 int distance=dy*31+dx;
 if(distance>0){
  int n=651-distance;const uint16_t*src=map+distance;
  int k=0;
  for(;k+4<=n;k+=4){
   map[k]=src[k];map[k+1]=src[k+1];map[k+2]=src[k+2];map[k+3]=src[k+3];
  }
  for(;k<n;k++)map[k]=src[k];
 }else if(distance<0){
  int k=651+distance;uint16_t*dst=map-distance;
  for(;k>=4;k-=4){
   dst[k-1]=map[k-1];dst[k-2]=map[k-2];dst[k-3]=map[k-3];dst[k-4]=map[k-4];
  }
  while(k){k--;dst[k]=map[k];}
 }
 int top=dy<0?-dy:0,bottom=dy>0?21-dy:21;
 if(dy<0&&!viewport_region(v,layer,h,ox,oy,0,0,31,-dy))return 0;
 if(dy>0&&!viewport_region(v,layer,h,ox,oy,0,bottom,31,dy))return 0;
 if(dx<0&&!viewport_region(v,layer,h,ox,oy,0,top,-dx,bottom-top))return 0;
 if(dx>0&&!viewport_region(v,layer,h,ox,oy,31-dx,top,dx,bottom-top))return 0;
 return 1;
}
/* Remove only rear tiles whose complete on-screen area is opaque in front. */
static __attribute__((noinline)) /* v170: ROM, cold */ void occlude(struct M1MapFrame*f){
 for(unsigned l=1;l<f->layers;l++)for(unsigned y=0;y<21;y++)for(unsigned x=0;x<31;x++){
  unsigned at=l*651+y*31+x;if(!f->refs[at])continue;
  int left=x*8-(f->scroll_x[l]&7),top=y*8-(f->scroll_y[l]&7),right=left+8,bottom=top+8,opaque=1;
  if(left<0)left=0;if(top<0)top=0;if(right>240)right=240;if(bottom>160)bottom=160;
  if(left>=right||top>=bottom){f->refs[at]=0;continue;}
  unsigned width=right-left,mask=(1u<<width)-1;
  for(int yy=top;yy<bottom;yy++){
   unsigned covered=0;
   for(unsigned front=0;front<l;front++){
    unsigned fx=left+(f->scroll_x[front]&7),col=fx>>3,shift=fx&7;
    unsigned fy=yy+(f->scroll_y[front]&7),base=front*651+(fy>>3)*31+col,row=fy&7;
    unsigned bits=assets->opacity[(assets->opacity_ids?assets->opacity_ids[f->refs[base]]:f->refs[base])*8+row]>>shift;
    if(shift+width>8)bits|=(unsigned)assets->opacity[(assets->opacity_ids?assets->opacity_ids[f->refs[base+1]]:f->refs[base+1])*8+row]<<(8-shift);
    covered|=bits;
   }
   if((covered&mask)!=mask){opaque=0;break;}
  }
  if(opaque)f->refs[at]=0;
 }
}
/* v170: the 2x2304-byte request bitmaps stay zero between calls; only the
 * bits this call set (tile 0 plus its upload list) are cleared again.
 * Repeated refs within a layer row-run skip the ROM id lookup. Same result
 * and upload order as the full-clear version. */
/* perf: only the full-plan fallback uses this now; ROM. */
static __attribute__((noinline)) int group_fits(struct State*s,unsigned mask,unsigned *failed){
 unsigned counts[2]={1,1};
 for(unsigned g=0;g<2;g++){struct M1TileStream*t=&s->stream[g];if(t->requested_dirty){for(unsigned i=0;i<M1_ROM_TILES/32;i++)((uint32_t*)t->requested)[i]=0;t->requested_dirty=0;}t->requested[0]=1;}
 int fits=1;
 for(unsigned l=0;l<s->frame.layers&&fits;l++){
  unsigned g=(mask>>l)&1;struct M1TileStream*t=&s->stream[g];uint8_t*req=t->requested;unsigned cap=t->capacity,n=counts[g];
  const uint16_t*refs=&s->frame.refs[l*651];unsigned prev=65536;
  for(unsigned i=0;i<651;i++){
   unsigned ref=refs[i];if(ref==prev)continue;prev=ref;
   unsigned id=assets->ids4[ref];uint8_t*b=&req[id>>3];unsigned bit=1u<<(id&7);
   if(!(*b&bit)){*b|=bit;if(++n>cap){n--;*b&=~bit;fits=0;break;}t->uploads[n-2].rom_tile=id;}
  }
  /* Every assignment retaining the overflowing subset in this bank
   * must also overflow. There are at most four layers. */
  if(!fits&&failed){
   unsigned subset=(g?mask:~mask)&((1u<<(l+1))-1);
   for(unsigned m=0;m<(1u<<s->frame.layers);m++)
    if(((g?m:~m)&subset)==subset)*failed|=1u<<m;
  }
  counts[g]=n;
 }
 for(unsigned g=0;g<2;g++){struct M1TileStream*t=&s->stream[g];
  /* Every bit in this scratch set is ours. Clear whole touched words
   * instead of rereading each byte and masking individual bits. */
  uint32_t*words=(uint32_t*)t->requested;
  if(counts[g]>192){
   for(unsigned i=0;i<M1_ROM_TILES/32;i+=8)
    words[i]=words[i+1]=words[i+2]=words[i+3]=words[i+4]=words[i+5]=words[i+6]=words[i+7]=0;
  }else{
   words[0]=0;
   for(unsigned i=0;i+1<counts[g];i++)words[t->uploads[i].rom_tile>>5]=0;
  }
  if(fits)t->upload_count=counts[g]-1;}
 return fits;
}
static __attribute__((noinline)) int groups(struct State*s){
 unsigned failed=0;
 if(group_fits(s,s->groups,&failed))return 1;
 for(unsigned mask=0;mask<(1u<<s->frame.layers);mask++)if(!(failed&(1u<<mask))&&group_fits(s,mask,&failed)){s->groups=mask;return 1;}return 0;
}
/* A scrolling ring map keeps its overlapping cells in their hardware slots.
 * Visit only the exposed rectangles, rather than testing all 651 cells of
 * every layer to discover that almost all of them can be skipped. */
static M1HOT void map_region(struct State*s,unsigned l,unsigned x0,unsigned y0,unsigned x1,unsigned y1){
 struct M1MapFrame*f=&s->frame;struct M1TileStream*t=&s->stream[(s->groups>>l)&1];
 for(unsigned y=y0;y<y1;y++)for(unsigned x=x0;x<x1;x++){
  unsigned n=l*651+y*31+x,row=((f->scroll_y[l]>>3)+y)&31,at=row*32+(((f->scroll_x[l]>>3)+x)&31);
  unsigned id=m1_stream_find(t,assets->ids4[f->refs[n]])|assets->attrs4[f->refs[n]];
  if(f->maps[l][at]!=id){
   f->maps[l][at]=id;unsigned col=at&31;
   if(!(f->dirty_rows[l]&(1u<<row))){s->dirty_start[l][row]=col;s->dirty_end[l][row]=col+1;}
   else{if(col<s->dirty_start[l][row])s->dirty_start[l][row]=col;if(col>=s->dirty_end[l][row])s->dirty_end[l][row]=col+1;}
   f->dirty_rows[l]|=1u<<row;
  }
 }
}
static __attribute__((noinline)) void resize_pool1(struct State*s,unsigned capacity){
 m1_stream_init(&s->stream[1],capacity);
 for(unsigned i=0;i<capacity;i++)s->stream[1].pinned[i]=1;
}
static __attribute__((noinline)) int hud_budget(struct NativeVideo*v,struct State*s,unsigned count){
 /* The fourth map disables BG HUD, but need not evict the world tile
  * cache. Keep the reserved HUD arena until tile pressure requires it. */
 /* Experimental always-OBJ HUD: release its BG tile arena. */
 (void)count;
 unsigned capacity=768;
 v->hud_active=0;
 if(s->stream[1].capacity==capacity)return 0;
 resize_pool1(s,capacity);s->planned=0;return 1;
}
/* Sparse source animation follows destruction; cached maps remain unchanged. */
static __attribute__((noinline)) unsigned animate_refs155(struct State*s,unsigned layer,unsigned phase){
 unsigned image=s->history[s->cache_plane[layer]].image;
 const struct M1Image*m=&assets->images[image];
 const struct AutoSet158*set=&auto_sets158[assets-cartridges];const struct AutoRowSet*rows=&auto_row_sets[assets-cartridges];unsigned active=0;
 /* A sorted, unique entry per source cell. The shared mask is consumed
  * only on a phase flip, after these refs have just been rebuilt. */
 uint32_t*changed=s->animation_cells[layer];
 for(int y=0;y<21;y++)changed[y]=0;
 int oy=s->cache_y[layer],begin=oy<0?-oy:0,end_y=m->height-oy;
 if(end_y>21)end_y=21;
 if(begin>=end_y)return 0;
 const uint16_t*bounds=rows->rows+rows->images[image];
 if(bounds[oy+begin]==bounds[oy+end_y])return 0;
 for(int y=begin;y<end_y;y++){
  int yy=oy+y;unsigned start_index=bounds[yy],limit=bounds[yy+1];
  if(start_index==limit)continue;
  for(int x=0;x<31;){
   int xx=s->cache_x[layer]+x,end=31;
   if(assets->repeat_x_mask&(1u<<image)){int start=(m->origin_x+7)/8;int wrapped=(xx-start)%48;if(wrapped<0)wrapped+=48;xx=start+wrapped;if(end>x+48-wrapped)end=x+48-wrapped;}
   if(xx<0){int skip=-xx;if(skip>end-x)skip=end-x;x+=skip;continue;}
   if(xx>=m->width){x=end;continue;}
   if(end>x+(int)m->width-xx)end=x+m->width-xx;
   unsigned first=(image<<24)+yy*m->width+xx,last=first+end-x,lo=start_index,hi=limit;
   while(lo<hi){unsigned mid=(lo+hi)/2;if(set->data[mid].key<first)lo=mid+1;else hi=mid;}
   for(;lo<limit&&set->data[lo].key<last;lo++){
    const struct AutoTile158*a=&set->data[lo];unsigned col=x+a->key-first,at=layer*651+y*31+col;
    if(s->frame.refs[at]==a->base){
     s->frame.refs[at]=a->phase[phase];active=1;
     if(a->phase[0]!=a->phase[1])changed[y]|=1u<<col;
    }
   }
   x=end;
  }
 }
 return active;
}
static __attribute__((noinline)) unsigned animation_tick155(struct NativeVideo*v,struct State*s){
 s->animation_clock+=(uint8_t)(v->auto_frame-s->animation_last);s->animation_last=v->auto_frame;unsigned phase=(s->animation_clock>>(assets==&cartridges[0]?4:3))&1;
 unsigned dirty=s->animation_phase!=phase?s->animation_layers:0;
 s->animation_phase=phase;return dirty;
}
/* Each 31x21 layer has an odd length. Use aligned blocks only when
 * both pointers permit them, never loading across the layer boundary. */
static __attribute__((noinline)) void copy_refs(uint16_t*restrict dst,const uint16_t*restrict src){
 unsigned n=651;
 if((((uintptr_t)src^(uintptr_t)dst)&2)==0){
  if((uintptr_t)src&2){*dst++=*src++;n--;}
  typedef uint32_t Word __attribute__((may_alias));
  while(n>=8){
   Word*d=(Word*)(void*)dst;const Word*p=(const Word*)(const void*)src;
   d[0]=p[0];d[1]=p[1];d[2]=p[2];d[3]=p[3];
   dst+=8;src+=8;n-=8;
  }
 }else while(n>=4){
  dst[0]=src[0];dst[1]=src[1];dst[2]=src[2];dst[3]=src[3];
  dst+=4;src+=4;n-=4;
 }
 while(n--)*dst++=*src++;
}
static __attribute__((noinline)) void animation_refs155(struct NativeVideo*v,struct State*s,unsigned count){
 struct M1MapFrame*f=&s->frame;
 for(unsigned l=0;l<count;l++)copy_refs(f->refs+l*651,v->backgrounds.maps[l]);
 s->animation_layers=0;
 for(unsigned l=0;l<count;l++)if(animate_refs155(s,l,s->animation_phase))s->animation_layers|=1u<<l;
}
static __attribute__((noinline)) void map_changed_animation(struct State*s,unsigned l){
 for(unsigned y=0;y<21;y++){
  uint32_t bits=s->animation_cells[l][y];
  while(bits){
   unsigned x=fast_ctz(bits),end=x+1;bits&=bits-1;
   /* Adjacent changes are a single contiguous run in viewport space;
    * map_region handles the wrap at each hardware row boundary. */
   while(bits&(1u<<end)){end++;bits&=bits-1;}
   map_region(s,l,x,y,end,y+1);
  }
 }
}
static __attribute__((noinline)) void map_dirty_regions(struct State*s,unsigned full,unsigned animation_dirty,const int*dxs,const int*dys){
 for(unsigned l=0;l<s->frame.layers;l++){
  int dx=dxs[l],dy=dys[l];
  if((full&(1u<<l))||dx<=-31||dx>=31||dy<=-21||dy>=21){map_region(s,l,0,0,31,21);continue;}
  unsigned top=dy<0?-dy:0,bottom=dy>0?21-dy:21;
  if(top)map_region(s,l,0,0,31,top);if(bottom<21)map_region(s,l,0,bottom,31,21);
  if(dx<0)map_region(s,l,0,top,-dx,bottom);if(dx>0)map_region(s,l,31-dx,top,31,bottom);
  if(animation_dirty&(1u<<l))map_changed_animation(s,l);
 }
}


/* ---- perf: source-tracked background plan ------------------------------
 * Most replans are caused only by a layer crossing an 8-pixel boundary or
 * by an animation phase flip. Instead of rescanning all on-screen cells
 * (group_fits + a hash find per unique id), update per-slot cell counts for
 * the cells that leave, enter or animate, then plan from the live slots.
 * Anything else (patches, layout/pool/culling changes) uses the original
 * full plan, after which the counts are rebuilt from the committed maps. */
volatile uint32_t m1_delta_plans,m1_full_plans;
#ifdef M1_VERIFY
volatile uint32_t m1_verify_checks,m1_verify_bad;
#endif
static inline void rc_inc(struct State*s,uint16_t*c,unsigned g,unsigned slot){if(!c[slot]++){s->live[g][slot>>5]|=1u<<(slot&31);if(slot)s->nz[g]++;}}
static inline void rc_dec(struct State*s,uint16_t*c,unsigned g,unsigned slot){if(!--c[slot]){s->live[g][slot>>5]&=~(1u<<(slot&31));if(slot)s->nz[g]--;}}
/* dxs/dys: cache movement already applied this prepare but not yet mapped
 * (0 when counting the committed frame on a quiet tick). */
static __attribute__((noinline)) void rc_rebuild(struct NativeVideo*v,struct State*s,const int*dxs,const int*dys){
 uint16_t(*rc)[M1_VRAM_TILES]=slot_counts(v);struct M1MapFrame*f=&s->frame;
 for(unsigned g=0;g<2;g++){for(unsigned i=0;i<M1_VRAM_TILES/2;i++)((uint32_t*)rc[g])[i]=0;for(unsigned i=0;i<32;i++)s->live[g][i]=0;s->nz[g]=0;}
 for(unsigned l=0;l<f->layers;l++){
  unsigned g=(s->groups>>l)&1;const uint16_t*map=f->maps[l];
  int px=s->cache_x[l]-(dxs?dxs[l]:0),py=s->cache_y[l]-(dys?dys[l]:0);
  for(unsigned y=0;y<21;y++){unsigned row=((unsigned)(py+(int)y)&31)*32;
   for(unsigned x=0;x<31;x++)rc_inc(s,rc[g],g,map[row+((unsigned)(px+(int)x)&31)]&1023);}
 }
}
#ifdef M1_VERIFY
#define MIX(x) (h=(h^(uint32_t)(x))*16777619u)
/* Original plan inputs without touching residency: fit, ordered missing ids
 * and the pinned resident slot set. */
static uint32_t reference_digest(struct State*s,int*fits){
 uint32_t h=2166136261u;*fits=group_fits(s,s->groups,0);MIX(*fits);
 if(*fits)for(unsigned g=0;g<2;g++){struct M1TileStream*t=&s->stream[g];uint32_t pins[32]={0};
  for(unsigned i=0;i<t->upload_count;i++){unsigned id=t->uploads[i].rom_tile,slot=m1_stream_find(t,id);if(slot!=65535)pins[slot>>5]|=1u<<(slot&31);else MIX(id);}
  MIX(0xfeed);for(unsigned i=0;i<32;i++)MIX(i?pins[i]:pins[i]&~1u);}
 return h;
}
static uint32_t delta_digest(struct State*s,const unsigned*needed){
 uint32_t h=2166136261u;MIX(1);
 for(unsigned g=0;g<2;g++){struct M1TileStream*t=&s->stream[g];
  for(unsigned i=0;i<needed[g];i++)MIX(t->uploads[i].rom_tile);
  MIX(0xfeed);for(unsigned i=0;i<32;i++)MIX(i?s->live[g][i]:s->live[g][i]&~1u);}
 return h;
}
#undef MIX
#endif
static void clear_requests(struct State*s,const unsigned*needed){
 for(unsigned g=0;g<2;g++){struct M1TileStream*t=&s->stream[g];for(unsigned i=0;i<needed[g];i++){unsigned id=t->uploads[i].rom_tile;t->requested[id>>3]&=(uint8_t)~(1u<<(id&7));}}
}
/* Returns 1 planned, 0 not applicable (caller runs the full plan; counts are
 * then rebuilt), -1 fault. */
static __attribute__((noinline)) int delta_plan(struct NativeVideo*v,struct State*s,const int*dxs,const int*dys,unsigned animation_dirty,unsigned patched){
 struct M1MapFrame*f=&s->frame;uint16_t(*rc)[M1_VRAM_TILES]=slot_counts(v);uint16_t*cells=miss_cells(v);
 unsigned needed[2]={0,0},miss=0;
 for(unsigned l=0;l<f->layers;l++){int dx=dxs[l],dy=dys[l];if(dx<=-31||dx>=31||dy<=-21||dy>=21)return 0;}
 for(unsigned g=0;g<2;g++){struct M1TileStream*t=&s->stream[g];if(t->requested_dirty){for(unsigned i=0;i<M1_ROM_TILES/32;i++)((uint32_t*)t->requested)[i]=0;t->requested_dirty=0;}}
 /* Refresh refs of layers whose cached maps moved or whose animation flipped;
  * other layers keep identical refs (same maps, phase-independent). */
 unsigned touched=animation_dirty|patched;
 for(unsigned l=0;l<f->layers;l++)if(dxs[l]||dys[l]||(touched&(1u<<l))){
  uint16_t*refs=&f->refs[l*651];const uint16_t*maps=v->backgrounds.maps[l];copy_refs(refs,maps);
  s->animation_layers&=(uint8_t)~(1u<<l);if(animate_refs155(s,l,s->animation_phase))s->animation_layers|=(uint8_t)(1u<<l);
 }
 for(unsigned l=0;l<f->layers;l++){
  int dx=dxs[l],dy=dys[l];if(!dx&&!dy&&!(touched&(1u<<l)))continue;
  unsigned g=(s->groups>>l)&1;uint16_t*c=rc[g];const uint16_t*map=f->maps[l];struct M1TileStream*t=&s->stream[g];
  int cx=s->cache_x[l],cy=s->cache_y[l],px=cx-dx,py=cy-dy;
  /* Cells leaving the viewport: their committed map entries still hold their slots. */
  if(dx||dy)for(int oy=0;oy<21;oy++){int ny=oy-dy;unsigned ring=((unsigned)(py+oy)&31)*32;
   if(ny<0||ny>=21){for(int ox=0;ox<31;ox++)rc_dec(s,c,g,map[ring+((unsigned)(px+ox)&31)]&1023);continue;}
   if(dx>0)for(int ox=0;ox<dx;ox++)rc_dec(s,c,g,map[ring+((unsigned)(px+ox)&31)]&1023);
   if(dx<0)for(int ox=31+dx;ox<31;ox++)rc_dec(s,c,g,map[ring+((unsigned)(px+ox)&31)]&1023);
  }
  /* Entering and animated cells, in row-major (first-appearance) order. */
  uint32_t rows[21];
  for(int y=0;y<21;y++){int oy=y+dy;
   if(oy<0||oy>=21)rows[y]=0x7fffffffu;
   else rows[y]=dx>0?(0x7fffffffu>>(31-dx))<<(31-dx):dx<0?0x7fffffffu>>(31+dx):0;
  }
  uint32_t entering[21];for(int y=0;y<21;y++)entering[y]=rows[y];
  if(animation_dirty&(1u<<l))for(int y=0;y<21;y++)rows[y]|=s->animation_cells[l][y];
  if(patched&(1u<<l))for(unsigned k=0;k<s->patch_count;k++)if(s->patch_layer[k]==l){
   int x=s->patch_x[k]-cx,y=s->patch_y[k]-cy;if(x>=0&&x<31&&y>=0&&y<21)rows[y]|=1u<<x;}
  for(int y=0;y<21;y++){uint32_t bits=rows[y];unsigned ring=((unsigned)(cy+y)&31)*32;
   while(bits){unsigned x=fast_ctz(bits);bits&=bits-1;
    if(!(entering[y]&(1u<<x)))rc_dec(s,c,g,map[ring+((unsigned)(cx+(int)x)&31)]&1023);
    unsigned at=l*651+(unsigned)y*31+x,id=assets->ids4[f->refs[at]],slot=m1_stream_find(t,id);
    if(slot!=65535){rc_inc(s,c,g,slot);continue;}
    if(miss>=512){clear_requests(s,needed);return 0;}
    cells[miss++]=(uint16_t)at;
    uint8_t*b=&t->requested[id>>3];unsigned bit=1u<<(id&7);
    if(!(*b&bit)){*b|=(uint8_t)bit;t->uploads[needed[g]++].rom_tile=(uint16_t)id;}
   }
  }
 }
 clear_requests(s,needed);
 int fits=1;for(unsigned g=0;g<2;g++)if(1u+s->nz[g]+needed[g]>s->stream[g].capacity)fits=0;
#ifdef M1_VERIFY
 {uint32_t mine=delta_digest(s,needed);int rf;uint32_t ref=reference_digest(s,&rf);
  m1_verify_checks++;if(rf!=fits||(fits&&ref!=mine))m1_verify_bad++;
  if(fits){unsigned n[2]={0,0}; /* reference_digest reused uploads[] */
   for(unsigned k=0;k<miss;k++){unsigned l=cells[k]/651,g=(s->groups>>l)&1;struct M1TileStream*t=&s->stream[g];unsigned id=assets->ids4[f->refs[cells[k]]];
    uint8_t*b=&t->requested[id>>3];unsigned bit=1u<<(id&7);if(!(*b&bit)){*b|=(uint8_t)bit;t->uploads[n[g]++].rom_tile=(uint16_t)id;}}
   clear_requests(s,n);}}
#endif
 if(!fits)return 0;
 for(unsigned g=0;g<2;g++)if(!m1_stream_plan_live_fit(&s->stream[g],s->live[g],needed[g]))return -1;
 for(unsigned k=0;k<miss;k++){unsigned l=cells[k]/651,g=(s->groups>>l)&1;
  rc_inc(s,rc[g],g,m1_stream_find(&s->stream[g],assets->ids4[f->refs[cells[k]]]));}
 return 1;
}
static __attribute__((noinline)) void map_patched(struct State*s){
 /* In a successful incremental plan every changed patch location is
  * recorded, and group assignment, culling and cache identity are fixed.
  * Revisit those cells directly instead of remapping the entire plane. */

  for(unsigned k=0;k<s->patch_count;k++){
   unsigned l=s->patch_layer[k];if(l>=s->frame.layers)continue;
   unsigned x=s->patch_x[k]-s->cache_x[l],y=s->patch_y[k]-s->cache_y[l];
   if(x<31&&y<21)map_region(s,l,x,y,x+1,y+1);
  }

}
M1HOT int m1_runtime_prepare(struct NativeVideo*v){
 struct State*s=state(v);struct M1MapFrame*f=&s->frame;struct SceneRuntime*r=v->world->scene_runtime;
 unsigned order[4],count=0,changed=0,scroll_changed=0,full=0,old_groups=s->groups,old_culling=s->culling;int delta_x[4]={0},delta_y[4]={0};
 for(unsigned p=0;p<4;p++){
  history(v,p);if(s->history[p].image>=assets->image_count||!v->world->video.views[p].valid)continue;
  /* Source columns are one-based; NativeTileVideo stores column-1.
   * The view's first_column is the preceding source column, hence the
   * first stored entry is [first], including the one-column edge case. */
  int visible=(v->world->video.native_visible>>p)&1;
  if(visible)order[count++]=p;
 }
 for(unsigned i=1;i<count;i++){unsigned p=order[i],j=i;while(j&&v->world->video.views[order[j-1]].first_column<v->world->video.views[p].first_column){order[j]=order[j-1];j--;}order[j]=p;}
 /* Reserve BG3 and its tile arena only when all world planes fit. */
 if(hud_budget(v,s,count))full=15;
 /* All active source planes are retained. */
 if(f->layers!=count){changed=1;full=15;}f->layers=count;f->ref_count=count*651;
 int stable_x[4],stable_y[4];stable_scrolls(v,s,r,order,count,stable_x,stable_y);
 for(unsigned l=0;l<count;l++){
  unsigned p=order[l];int sx=stable_x[l],sy=stable_y[l];
  int ox=floor8(sx),oy=floor8(sy);f->scroll_x[l]=sx&255;f->scroll_y[l]=sy&255;
  if(s->previous_sx[l]!=f->scroll_x[l]||s->previous_sy[l]!=f->scroll_y[l])scroll_changed=1;
  s->previous_sx[l]=f->scroll_x[l];s->previous_sy[l]=f->scroll_y[l];
  s->priority[l]=v->world->video.views[p].first_column>=v->world->video.pools.upper_begin?1:3;
  struct History*h=&s->history[p];
  delta_x[l]=ox-s->cache_x[l];delta_y[l]=oy-s->cache_y[l];
  if(!s->planned||!s->cache_valid[l]||s->cache_plane[l]!=p||s->cache_image[l]!=h->image||s->cache_revision[l]!=h->revision)full|=1u<<l;
  if(!s->cache_valid[l]||s->cache_plane[l]!=p||s->cache_image[l]!=h->image||s->cache_revision[l]!=h->revision||s->cache_x[l]!=ox||s->cache_y[l]!=oy){
   changed=1;if(full&(1u<<l)){if(!viewport(v,l,h,ox,oy))return 0;}
   else if(!shift_viewport(v,l,h,ox,oy,delta_x[l],delta_y[l]))return 0;
   s->cache_valid[l]=1;s->cache_plane[l]=p;s->cache_image[l]=h->image;s->cache_revision[l]=h->revision;s->cache_x[l]=ox;s->cache_y[l]=oy;
  }

 }
 unsigned animation_dirty=animation_tick155(v,s);
 if(animation_dirty)changed=1;
 unsigned patched=s->patched,layout_full=full;
 if(s->patched){changed=1;full|=s->patched;s->patched=0;}
 if(s->planned&&!changed&&(!s->culling||!scroll_changed)){
  /* perf: rebuild slot counts on a quiet tick, not on the heavy full replan. */
  if(s->rc_pending&&!s->culling){rc_rebuild(v,s,0,0);s->delta_valid=1;s->delta_groups=s->groups;s->rc_pending=0;}
  v->backgrounds.depth4=1;v->backgrounds.ready=1;return 1;}
 int delta=0;
 /* Counts deferred from a full replan describe the committed maps, which
  * nothing has changed since; rebuild them now, off the heavy tick. */
 if(s->rc_pending&&!old_culling&&!layout_full){rc_rebuild(v,s,delta_x,delta_y);s->delta_valid=1;s->delta_groups=s->groups;s->rc_pending=0;}
 if(!layout_full&&!s->patch_overflow&&!old_culling&&s->delta_valid&&s->groups==s->delta_groups&&!(s->pool1_scratch&&(s->groups&((1u<<f->layers)-1)))){delta=delta_plan(v,s,delta_x,delta_y,animation_dirty,patched);if(delta<0)return 0;}
 if(delta)m1_delta_plans++;
 else{
 m1_full_plans++;s->delta_valid=0;s->rc_pending=0;
 animation_refs155(v,s,count);
 s->culling=0;
 if(!groups(s)){
  int resized=s->stream[1].capacity==512;
  if(resized){v->hud_active=0;v->hud_blocked=1;resize_pool1(s,768);full=15;}
  if(!resized||!groups(s)){s->culling=1;occlude(f);if(!groups(s))return 0;}
 }
 }
 if(v->hud_active)v->hud_blocked=0;
 if(!delta){
 /* Main may have used an inactive character block as transfer scratch.
  * Its old residency records must be invalidated before that block returns. */
 if(s->pool1_scratch&&(s->groups&((1u<<f->layers)-1))){
  m1_stream_init(&s->stream[1],s->stream[1].capacity);s->pool1_scratch=0;
  if(!group_fits(s,s->groups,0))return 0;
 }
 for(unsigned g=0;g<2;g++)if(!m1_stream_plan_unique(&s->stream[g],s->stream[g].upload_count))return 0;
 }
 if(old_groups!=s->groups||old_culling||s->culling)full=15;
 s->planned=1;
 if(delta&&patched){map_patched(s);full=0;}
 s->patch_count=0;s->patch_overflow=0;
 map_dirty_regions(s,full,animation_dirty,delta_x,delta_y);
 if(s->culling){s->delta_valid=0;s->rc_pending=0;}else if(!delta)s->rc_pending=1;
 v->backgrounds.ready=1;v->backgrounds.map_count=count;v->backgrounds.depth4=1;v->backgrounds.native_tiles+=count*651;v->backgrounds.count=1792;
 return 1;
}
static void copy(const void*src,unsigned dst,unsigned words){volatile uint32_t*d=(volatile uint32_t*)0x040000d4;d[2]=0;d[0]=(uintptr_t)src;d[1]=dst;__asm__ volatile("":::"memory");d[2]=0x84000000|words;while(d[2]&0x80000000){} }
static int display_hidden(void){
 const volatile uint16_t*io=(const volatile uint16_t*)0x04000000;
 unsigned control=io[0];if(control&128)return 1;
 if(control&7)return 0;
 const volatile uint16_t*pal=(const volatile uint16_t*)0x05000000;
 if(pal[0]&32767)return 0;
 /* BLDY is write-only: its readback is open bus, not the displayed fade.
  * Only actual black palette data proves this unblanked display hidden. */
 for(unsigned i=1;i<256;i++)if(pal[i]&32767)return 0;
 if(control&0x1000){
  const volatile uint16_t*oam=(const volatile uint16_t*)0x07000000;unsigned banks=0;
  for(unsigned i=0;i<128;i++){
   unsigned a=oam[i*4];if(!(a&0x100)&&(a&0x200))continue;
   if(a&0x2000){for(unsigned j=1;j<256;j++)if(pal[256+j]&32767)return 0;return 1;}
   banks|=1u<<(oam[i*4+2]>>12);
  }
  for(unsigned bank=0;bank<16;bank++)if(banks&(1u<<bank))for(unsigned i=1;i<16;i++)if(pal[256+bank*16+i]&32767)return 0;
 }
 return 1;
}
void m1_runtime_prestage_background(struct NativeVideo*v){
 struct State*s=state(v);
 if(s->stream[0].upload_count+s->stream[1].upload_count<96)return;
 int black=0;
 if(!s->committed){
  /* Forced blank or actual black BG/OBJ palette data proves the previous
   * display hidden. Include unused colors in active OBJ banks; a hardware
   * fade alone is insufficient because BLDY cannot be read back. */
  black=display_hidden();
  if(!black&&!s->inherited_display)return;
 }
 for(unsigned g=0;g<2;g++){
  struct M1TileStream*t=&s->stream[g];unsigned kept=0;
  for(unsigned i=0;i<t->upload_count;){
   struct M1TileUpload u=t->uploads[i];
   if(!black&&(t->pinned[u.vram_tile]&2)){t->uploads[kept++]=u;i++;continue;}
   unsigned first=i++;
   while(i<t->upload_count&&(black||!(t->pinned[t->uploads[i].vram_tile]&2))&&t->uploads[i].rom_tile==u.rom_tile+i-first&&t->uploads[i].vram_tile==u.vram_tile+i-first)i++;
   copy(assets->tiles4+u.rom_tile*8,0x06000000+g*0x8000+u.vram_tile*32,(i-first)*8);
  }
  t->upload_count=kept;
 }
}
unsigned m1_runtime_heavy_transfer_bytes(struct NativeVideo*v){
 struct State*s=state(v);unsigned tiles=s->stream[0].upload_count+s->stream[1].upload_count;
 /* Include setup cost for fragmented streams. An isolated tile
  * consumes a DMA setup in addition to the tile bytes. */
 if(tiles<48)return 0;
 unsigned bytes=tiles*32+448;
 for(unsigned g=0;g<2;g++){
  const struct M1TileStream*t=&s->stream[g];
  for(unsigned i=0;i<t->upload_count;i++)
   if(!i||t->uploads[i].rom_tile!=t->uploads[i-1].rom_tile+1||
      t->uploads[i].vram_tile!=t->uploads[i-1].vram_tile+1)bytes+=48;
 }
 for(unsigned l=0;l<s->frame.layers;l++)for(unsigned y=0;y<32;y++)if(s->frame.dirty_rows[l]&(1u<<y))
  bytes+=2*(((s->dirty_end[l][y]+1u)&~1u)-(s->dirty_start[l][y]&~1u));
 return bytes;
}
void m1_runtime_prestage_objects(struct NativeVideo*v,unsigned background_bytes){
 struct State*s=state(v);
 /* Both the displayed and next frame must leave pool1 unused. Tile0 is
  * refreshed by BG commit, so scratch starts at tile1, below screen maps. */
 if(v->hud_active)return;
 if(!s->committed||s->committed_groups||(s->groups&((1u<<s->frame.layers)-1)))return;
 unsigned bytes=native_object_prestage(&v->objects.frame,0x06008020,0x5fe0,background_bytes);
 if(bytes){s->pool1_scratch=1;s->staged_frames++;s->staged_bytes+=bytes;}
}
M1DMA int m1_runtime_commit(struct NativeVideo*v){
 struct State*s=state(v);struct M1MapFrame*f=&s->frame;
 for(unsigned g=0;g<2;g++){
  struct M1TileStream*t=&s->stream[g];unsigned base=0x06000000+g*0x8000;copy(assets->tiles4,base,8);
  for(unsigned i=0;i<t->upload_count;){struct M1TileUpload*u=&t->uploads[i];unsigned first=i++;while(i<t->upload_count&&t->uploads[i].rom_tile==u->rom_tile+i-first&&t->uploads[i].vram_tile==u->vram_tile+i-first)i++;copy(assets->tiles4+u->rom_tile*8,base+u->vram_tile*32,(i-first)*8);}
  t->upload_count=0;
 }
 for(unsigned l=0;l<f->layers;l++){
  /* Transfer only changed columns; round outward for word-aligned DMA.
   * Adjacent whole rows can still share one DMA command. */
  /* Skip unchanged rows without walking the whole layer in VBlank. */
  uint32_t rows=f->dirty_rows[l];
  while(rows){
   unsigned y=fast_ctz(rows);
   unsigned first=y++,start=s->dirty_start[l][first]&~1u,end=(s->dirty_end[l][first]+1u)&~1u;
   if(!start&&end==32)while(y<32&&(f->dirty_rows[l]&(1u<<y))&&s->dirty_start[l][y]==0&&s->dirty_end[l][y]==32)y++;
   rows=y==32?0:rows&(~0u<<y);
   unsigned at=first*32+start,words=((y-first-1)*32+end-start)/2;
   copy(f->maps[l]+at,0x0600e000+l*2048+at*2,words);
  }
  *(volatile uint16_t*)(0x04000008+l*2)=(((s->groups>>l)&1)<<3)|((28+l)<<8)|s->priority[l];
  *(volatile uint16_t*)(0x04000010+l*4)=f->scroll_x[l];*(volatile uint16_t*)(0x04000012+l*4)=f->scroll_y[l];f->dirty_rows[l]=0;
 }
 if(v->palette_pending||!s->committed){
  copy(native_display_colors(v->colors.colors,0),0x05000000,96);
  v->palette_pending=0;
 }
 s->committed_groups=s->groups&((1u<<f->layers)-1);s->committed=1;
 *(volatile uint16_t*)0x04000000=(*(volatile uint16_t*)0x04000000&~0xf00)|(((1u<<f->layers)-1)<<8);
 v->backgrounds.ready=v->colors.ready=0;return 1;
}
