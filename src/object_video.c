#include "object_video.h"
#include "../generated/object-masks.h"
#ifdef ROM_GRAPHICS
struct RomPlacement {
 int16_t flip_x,flip_y;
 uint16_t colors;
 uint8_t attr0_hi,attr1_hi;
};
_Static_assert(sizeof(struct RomPlacement)==8,"placement ABI");
extern const struct NativeScaledChunk rom_chunks[];
extern const struct RomPlacement rom_placement[];
extern const uint8_t native_scaled_sprite_pixels[];
extern const uint16_t rom_masks[][2];
#define native_chunk_masks rom_masks
#endif
#include "../generated/approved-player-data.h"
_Static_assert(sizeof(void*)!=4||sizeof(struct NativeObjectFrame)<=4352,"OBJ frame budget");
static uint8_t *bridge_scratch;static unsigned bridge_capacity,bridge_used;
void native_object_bridge_scratch(void*p,unsigned bytes){bridge_scratch=p;bridge_capacity=bytes;bridge_used=0;}
static int fail(struct NativeObjectFrame*f,unsigned reason){if(f&&!f->fault)f->fault=reason;return 0;}
/* v171 palette memo. Under an unchanged bank state, palette() is a pure
 * function of (colors on mask, mask): its first-fit scan returns the same
 * bank again. Every writer of palettes[]/palette_used[]/palette_count
 * empties the memo. The key is the mask plus the colors themselves,
 * verified inside the remembered bank (captured palettes are distinct
 * pointers even when their colors are equal). */
#define PALETTE_MEMO 8
static uint16_t memo_mask[PALETTE_MEMO];static uint8_t memo_slot[PALETTE_MEMO],memo_count,memo_next;
void native_object_palette_touch(void){memo_count=0;}
static void *tail_space(void){
 if(!bridge_scratch||bridge_used>bridge_capacity||
    bridge_capacity-bridge_used<sizeof(struct NativeObjectFrame))return 0;
 return bridge_scratch+bridge_used;
}
void *native_object_tail_save(const struct NativeObjectFrame*f){
 void *p=tail_space();
 if(p)__builtin_memcpy(p,f,sizeof *f);
 return p;
}
int native_object_tail_restore(struct NativeObjectFrame*f,const void*p){
 if(!p||p!=tail_space())return 0;
 __builtin_memcpy(f,p,sizeof *f);
 native_object_palette_touch();
 f->dense_layout=3;
 return 1;
}
void native_object_begin(struct NativeObjectFrame*f,unsigned budget){
 if(!f)return;native_object_bridge_scratch(0,0);f->mutable_generation=0;f->count=f->upload_count=f->tile_count=f->palette_count=f->affine_count=f->ready=f->fault=0;
 f->tile_budget=budget<=NATIVE_OBJ_TILE_LIMIT?budget:0;f->dense_layout=0;
 f->palette_protected=f->palette_spills=f->tile_compactions=0;f->compact_clean=0;f->palette_merges=f->palette_exact=f->palette_merge_error=0;f->palette_tolerance=5;
#if defined(__arm__) && defined(__thumb__)
 /* Clear the 512-byte upload table in four blocks without using DMA.
  * The valid flags are the only palette cache bytes that need clearing. */
 _Static_assert(sizeof(f->scratch.uploads)==512,"upload table size");
 _Static_assert(__builtin_offsetof(struct NativeObjectFrame,scratch.uploads)%4==0,"word alignment");
 uint16_t*cursor=f->scratch.uploads;
 const uint16_t*end=cursor+256;
 __asm__ volatile(
  "movs r2, #0\n"
  "movs r5, #0\n"
  "movs r6, #0\n"
  "movs r7, #0\n"
  "1:\n"
  ".rept 8\n"
  "stmia %0!, {r2,r5,r6,r7}\n"
  ".endr\n"
  "cmp %0, %1\n"
  "bne 1b\n"
  : "+&l"(cursor) : "l"(end) : "r2","r5","r6","r7","cc","memory");
#else
 for(unsigned i=0;i<256;i++)f->scratch.uploads[i]=0;
#endif
 for(unsigned i=0;i<16;i++){f->scratch.palettes[i].valid=0;f->palette_used[i]=0;}
 memo_count=0;
 if(!f->tile_budget)f->fault=NOBJ_TILES;
}
static unsigned used(const uint8_t*p,unsigned bytes){unsigned mask=0;for(unsigned i=0;i<bytes;i++)mask|=(1u<<(p[i]&15))|(1u<<(p[i]>>4));return mask&65534;}
/* Only a strict improvement can replace the current bank pair. Drop
 * rejected candidates on the first channel outside that bound. Ignore
 * transparent index 0 and bit 15 just like the full RGB555 scan. */
static __attribute__((section(".iwram.render_hot"),noinline,long_call,optimize("O2"))) unsigned shade_error(
 const uint16_t*a,const uint16_t*b,unsigned common,unsigned best){
 unsigned needed=0;
 for(common>>=1;common;common>>=1){
  a++;b++;
  if(!(common&1)||*a==*b)continue;
  unsigned ca=*a,cb=*b;
  for(unsigned shift=0;shift<15;shift+=5){
   int d=(int)((ca>>shift)&31)-(int)((cb>>shift)&31);
   unsigned error=d<0?-d:d;
   if(error>=best)return best;
   if(error>needed)needed=error;
  }
 }
 return needed;
}
/* On overflow only, merge two unprotected actor shade palettes. Every
 * occupied RGB channel changes by at most palette_tolerance/31; lock the bank against
 * a second approximation. HUD/player/projectile palettes stay exact. */
static __attribute__((noinline)) int merge_shades(struct NativeObjectFrame*f){
 memo_count=0;
 unsigned best=f->palette_tolerance+1,from=16,to=16;
 for(unsigned b=1;b<16;b++){
  if(f->palette_protected&(1u<<b))continue;
  for(unsigned a=0;a<b;a++){
   if(f->palette_protected&(1u<<a))continue;
   unsigned common=f->palette_used[a]&f->palette_used[b];
   unsigned needed=shade_error(f->palettes[a],f->palettes[b],common,best);
   if(!needed)needed=1;
   if(needed<best){best=needed;from=b;to=a;if(best==1)goto selected;}
  }
 }
selected:
 if(from<16){
  for(unsigned j=1;j<16;j++)if((f->palette_used[from]&~f->palette_used[to])&(1u<<j))f->palettes[to][j]=f->palettes[from][j];
  f->palette_used[to]|=f->palette_used[from];f->palette_protected|=1u<<to;
  for(unsigned i=0;i<f->count;i++)if((f->objects[i].attr2>>12)==from)f->objects[i].attr2=(f->objects[i].attr2&4095)|(to<<12);
  f->palette_merges++;if(best>f->palette_merge_error)f->palette_merge_error=best;return (int)from;
 }
 return -1;
}
/* Exhaustion is not necessarily a shortage of distinct displayable colors:
 * merge_shades requires TWO unlocked banks. Village debris can leave just
 * one. Fold that bank INTO a locked destination without changing any of its
 * occupied RGB entries. Only the unlocked source receives an approximation;
 * previously merged actors and exact HUD/player colors cannot drift again.
 * If every bank is locked, a new non-exact palette may share a stable bank
 * under the same tolerance. Exact requests must still allocate exact colors. */
static __attribute__((noinline)) int share_locked(struct NativeObjectFrame*f,const uint16_t*p,unsigned mask){
 memo_count=0;
 unsigned best=f->palette_tolerance+1,from=17,to=16;
 for(unsigned b=0;b<=16;b++){
  if(b<16){if(f->palette_protected&(1u<<b))continue;}
  else if(f->palette_exact)continue;
  const uint16_t*colors=b<16?f->palettes[b]:p;
  unsigned used_mask=b<16?f->palette_used[b]:mask;
  for(unsigned a=0;a<16;a++){
   if(!(f->palette_protected&(1u<<a)))continue;
   unsigned common=used_mask&f->palette_used[a];
   unsigned needed=shade_error(f->palettes[a],colors,common,best);
   if(needed<best){best=needed;from=b;to=a;if(!best)goto selected;}
  }
 }
selected:
 if(to==16)return -1;
 const uint16_t*colors=from<16?f->palettes[from]:p;
 unsigned used_mask=from<16?f->palette_used[from]:mask;
 for(unsigned j=1;j<16;j++)if((used_mask&~f->palette_used[to])&(1u<<j))f->palettes[to][j]=colors[j];
 f->palette_used[to]|=used_mask;
 if(from<16){
  for(unsigned i=0;i<f->count;i++)if((f->objects[i].attr2>>12)==from)f->objects[i].attr2=(f->objects[i].attr2&4095)|(to<<12);
  f->palette_used[from]=0;
 }
 f->palette_spills++;if(best>f->palette_merge_error)f->palette_merge_error=best;
 /* 0..15 is a reclaimed bank, 16..31 directly selects a stable palette. */
 return from<16?(int)from:16+(int)to;
}
/* First shared opaque index, numbered from 1 after dropping
 * transparent bit zero. Empty banks all use the same query. */
static const uint8_t first_opaque[256]={
 0,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,5,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,
 6,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,5,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,
 7,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,5,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,
 6,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,5,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,
 8,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,5,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,
 6,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,5,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,
 7,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,5,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,
 6,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,5,1,2,1,3,1,2,1,4,1,2,1,3,1,2,1,
};
static inline __attribute__((always_inline)) unsigned first_color(unsigned b){
 return (b&255)?first_opaque[b&255]:8+first_opaque[b>>8];
}
#define PALETTE_REMEMBER(slot_) do{unsigned k_=memo_count<PALETTE_MEMO?memo_count++:(memo_next++&(PALETTE_MEMO-1));memo_mask[k_]=(uint16_t)mask;memo_slot[k_]=(uint8_t)(slot_);}while(0)
static __attribute__((section(".iwram.obj_index_palette"),optimize("O2"),target("arm"),noinline,long_call)) int palette(struct NativeObjectFrame*f,const uint16_t*p,unsigned mask){
 if(!p){fail(f,NOBJ_METADATA);return -1;}
 /* Read colors on demand. For a rejected bank the first shared
  * color is usually the only one needed. Preserve a snapshot for
  * overlapping frame-owned source colors before updating any bank. */
 const uint16_t*c=p;
 for(unsigned k=0;k<memo_count;k++)if(memo_mask[k]==mask){
  unsigned i=memo_slot[k],b=mask>>1;const uint16_t*bank=f->palettes[i];
  if((f->palette_used[i]&mask)!=mask)continue;
  for(unsigned j=1;b;j++,b>>=1)if((b&1)&&bank[j]!=c[j])break;
  if(b)continue; /* same mask, other colors: try the next entry */
  if(f->palette_exact)f->palette_protected|=1u<<i;return (int)i;
 }
 int best=-1;unsigned score=0;
 for(unsigned i=0;i<f->palette_count;i++){
  if(!f->palette_used[i])continue;
  unsigned common=mask&f->palette_used[i],b=common>>1;const uint16_t*bank=f->palettes[i];
  /* Unrelated palettes almost always differ at their first common
   * index; test it before the ordered walk (same accept/reject set). */
  /* The first matching index and every lower bit are settled. */
  if(b){
   unsigned j=first_color(b);if(bank[j]!=c[j])continue;
   for(b>>=j,j++;b;j++,b>>=1)if((b&1)&&bank[j]!=c[j])break;
  }
  if(b)continue;
  if(common==mask){if(f->palette_exact)f->palette_protected|=1u<<i;PALETTE_REMEMBER(i);return (int)i;}
  unsigned count=0;for(unsigned bits=common;bits;bits&=bits-1)count++;
  if(best<0||count>score){best=(int)i;score=count;}
 }
 if(best>=0){
  uint16_t local[16];
  if((uintptr_t)p-(uintptr_t)f<sizeof *f){
   for(unsigned j=1,b=mask>>1;b;j++,b>>=1)if(b&1)local[j]=p[j];
   c=local;
  }
  for(unsigned j=1,b=mask>>1;b;j++,b>>=1)if(b&1)f->palettes[best][j]=c[j];
  f->palette_used[best]|=mask;if(f->palette_exact)f->palette_protected|=1u<<best;memo_count=0;PALETTE_REMEMBER(best);return best;}
 /* Keep actor colors at their previous hardware indices whenever this
  * needs no extra bank compared with the normal compatible-bank packing. */
 int slot=-1,empty=-1;unsigned first=first_color(mask>>1);
 for(unsigned i=0;i<16;i++)if(!f->palette_used[i]){
  if(empty<0)empty=i;unsigned b=mask>>1;const uint16_t*bank=f->palettes[i];
  if(b&&bank[first]!=c[first])continue;
  b>>=first;
  for(unsigned j=first+1;b;j++,b>>=1)if((b&1)&&bank[j]!=c[j])break;
  if(!b){slot=i;break;}
 }
 memo_count=0; /* every path below changes the bank state */
 if(slot<0)slot=empty<0?merge_shades(f):empty;
 if(slot<0){slot=share_locked(f,p,mask);if(slot>=16)return slot-16;}
 if(slot>=0&&(unsigned)slot>=f->palette_count)f->palette_count=slot+1;
 if(slot<0){fail(f,NOBJ_PALETTES);return -1;}
 f->palette_used[slot]=mask;for(unsigned j=0;j<16;j++)f->palettes[slot][j]=p[j];if(f->palette_exact)f->palette_protected|=1u<<slot;memo_count=0;PALETTE_REMEMBER(slot);return slot;
}
/* Reserve protected actors before approximate scenery can lock every bank.
 * Full source palette reservation is conservative and pressure-only. */
int native_object_reserve_exact_palette(struct NativeObjectFrame*f,const uint16_t*p){
 uint8_t exact=f->palette_exact;f->palette_exact=1;
 int slot=palette(f,p,65534);f->palette_exact=exact;return slot>=0;
}
/* Rare capacity recovery: pointer-different chunks can contain identical
 * bytes (notably repeated HUD cells). Compact exact duplicates before
 * declaring physical OBJ VRAM exhausted. Keep all pixels and OAM entries. */
static int equal_pixels(const uint8_t*a,const uint8_t*b,unsigned bytes){
 if(a==b)return 1;
 /* perf: word compare when both are word aligned (same result). */
 if(!(((uintptr_t)a|(uintptr_t)b|bytes)&3u)){
  const uint32_t*x=(const uint32_t*)a,*y=(const uint32_t*)b;
  for(unsigned i=0;i<bytes/4;i++)if(x[i]!=y[i])return 0;return 1;
 }
 for(unsigned i=0;i<bytes;i++)if(a[i]!=b[i])return 0;return 1;
}
/* A smaller texture may be an exact, tile-aligned substring of another.
 * Share its existing interval without changing a single source pixel. */
static int contained_tiles(const struct NativeObjectUpload*u,const uint8_t*p,unsigned count){
 if(count>u->count)return -1;
 uintptr_t start=(uintptr_t)u->pixels,at=(uintptr_t)p;
 /* Cropped rows retain a pointer into their original ROM texture. */
 if(at>=start&&at-start<=(u->count-count)*32u&&!((at-start)&31u))return (int)((at-start)/32u);
 /* Keep the original whole-texture byte deduplication. Searching every
  * possible content substring costs seconds on ARM7 in a crowded frame. */
 if(count!=u->count)return -1;
 /* perf: sampled-word reject (same result) before the full compare. */
 if(u->pixels!=p&&!(((uintptr_t)u->pixels|(uintptr_t)p)&3u)){
  const uint32_t*x=(const uint32_t*)u->pixels,*y=(const uint32_t*)p;unsigned n=count*8;
  if(x[n/2]!=y[n/2]||x[n-1]!=y[n-1]||x[0]!=y[0])return -1;
 }
 return equal_pixels(u->pixels,p,count*32)?0:-1;
}
/* FIX uses mutable tiles and may share texture data. Only add
 * ranges that cannot be reused by any other submitted upload. */
int native_probe_fix_tiles(const struct NativeObjectFrame*f,unsigned fixed){
 /* Actor spans are in ROM. Only equal-length byte matches can
  * alias FIX. Group by length once instead of scanning every actor
  * per mutable upload. Retain exact containment within FIX. */
 uint8_t head[65]={0},next[128];
 unsigned tiles=f->tile_count;
 for(unsigned j=fixed;j<f->upload_count;j++){
  unsigned size=f->uploads[j].count;
  if(size>64)return 0;
  next[j]=head[size];head[size]=j+1;
 }
 for(unsigned i=0;i<fixed;i++){
  const struct NativeObjectUpload*a=&f->uploads[i];
  if(a->count>64)return 0;
  unsigned j;
  for(j=0;j<fixed;j++){
   const struct NativeObjectUpload*b=&f->uploads[j];
   if(i==j||b->count<a->count)continue;
   if(contained_tiles(b,a->pixels,a->count)>=0)break;
  }
  if(j<fixed)continue;
  for(j=head[a->count];j;j=next[j-1])
   if(contained_tiles(&f->uploads[j-1],a->pixels,a->count)>=0)break;
  if(!j){tiles+=a->count;if(tiles>f->tile_budget)return 1;}
 }
 return 0;
}
/* perf: content fingerprint of a texture (3 sampled words). Equal bytes give
 * equal fingerprints, so a mismatch proves two textures differ. */
static unsigned texture_print(const uint8_t*p,unsigned count){
 /* Only a rejection filter. Confirm every hit against all bytes. */
 unsigned mid=count*16;
 if((uintptr_t)p&3u){unsigned v=0;for(unsigned i=0;i<4;i++)v|=(unsigned)(p[mid+i]^p[mid/2+i]^p[count*32-4+i])<<(8*i);return v^(v>>16);}
 const uint32_t*w=(const uint32_t*)p;
 unsigned v=w[count*4]^w[count*2]^w[count*8-1];
 return v^(v>>16);
}
#if defined(__arm__)
__attribute__((section(".iwram.pack"),noinline,long_call,optimize("Os")))
#endif
static unsigned pack_intervals(struct NativeObjectFrame*f,const uint8_t*perm,
 uint8_t*pos,uint16_t*new_tile,unsigned largest,unsigned requested){
 unsigned before=f->upload_count,clean=f->compact_clean,count=0,tiles=0;
 if(clean>before)clean=0;
 /* Use the transient upload index as two independent chains.
  * Keep the smallest matching index, as in the stable linear scan. */
 uint8_t*pages=(uint8_t*)f->scratch.uploads,*prints=pages+128;
 uint8_t*next_page=prints+128,*next_print=next_page+128;
 /* A parent spans at most two pages. Only its own start page
  * and the previous page can contain a matching texture start. */
 unsigned shift=5;while((1u<<shift)<largest*32u)shift++;
 for(unsigned i=0;i<128;i++)f->scratch.uploads[i]=0x8080;
 for(unsigned i=0;i<before;i++){
  struct NativeObjectUpload value=f->uploads[perm[i]];
  unsigned j=count;int offset=-1;
  uintptr_t at=(uintptr_t)value.pixels,page=at>>shift;
  unsigned print=texture_print(value.pixels,value.count);
  unsigned signature=(print^(print>>7))&127;
  for(unsigned k=prints[signature];k<count;k=next_print[k]){
   const struct NativeObjectUpload*u=&f->uploads[perm[pos[k]]];
   if(u->count!=value.count)break;
   if(perm[i]<clean&&perm[pos[k]]<clean)continue;
   if(equal_pixels(u->pixels,value.pixels,value.count*32)){j=k;offset=0;}
  }
  /* Equal lengths are already handled by the content chain. */
  if(value.count<largest){
   for(unsigned d=0;d<2;d++){
    uintptr_t pg=page-d;
    for(unsigned k=pages[(pg^(pg>>7))&127];k<count;k=next_page[k]){
     if(k>=j||(perm[i]<clean&&perm[pos[k]]<clean))continue;
     const struct NativeObjectUpload*u=&f->uploads[perm[pos[k]]];
     uintptr_t st=(uintptr_t)u->pixels;
     if(at>=st&&at-st<=(u->count-value.count)*32u&&!((at-st)&31u)){
      j=k;offset=(int)((at-st)/32u);
     }
    }
   }
  }
  if(j==count){
   if(tiles+value.count+requested>f->tile_budget)return 0;
   unsigned key=(page^(page>>7))&127;
   pos[count]=i; /* pos is free until OAM remapping */
   next_page[count]=pages[key];pages[key]=count;
   next_print[count]=prints[signature];prints[signature]=count;
   new_tile[i]=tiles;tiles+=value.count;count++;}
  else new_tile[i]=new_tile[pos[j]]+(unsigned)offset;
 }
 return count<<16|tiles;
}
static __attribute__((noinline)) int compact_tiles(struct NativeObjectFrame*f,unsigned requested){
 uint16_t old_tile[128],old_count[128],new_tile[128];
 /* perf: interval starts in pre-sort order (increasing when uploads were
  * appended/compacted normally) and each one's position after the sort. */
 uint16_t start[128];uint8_t perm[128],pos[128];
 unsigned before=f->upload_count,count=0,tiles=0,old_total=f->tile_count;
 /* perf: compaction depends only on the upload set. Uploads are only ever
  * appended between compactions, so an unchanged count means the same,
  * already compacted set: nothing to reclaim. */
 unsigned clean=f->compact_clean;
 if(clean>before)clean=0;
 if(before==clean)return 0;
 /* Sort indices only. A failed attempt never needs a physical
  * permutation, ordered interval check or OAM remapping. */
 unsigned largest=0;
 uint8_t bucket[128]={0};
 for(unsigned i=0;i<before;i++){
  unsigned n=f->uploads[i].count;
  if(n>largest)largest=n;
  if(n<128)bucket[n]++;
 }
 if(largest<128){
  unsigned at=0;for(unsigned c=largest+1;c-->0;){unsigned n=bucket[c];bucket[c]=(uint8_t)at;at+=n;}
  for(unsigned i=0;i<before;i++)perm[bucket[f->uploads[i].count]++]=(uint8_t)i;
 }else{
  for(unsigned i=0;i<before;i++){
   unsigned j=i;
   while(j&&f->uploads[perm[j-1]].count<f->uploads[i].count){perm[j]=perm[j-1];j--;}
   perm[j]=i;
  }
 }
 unsigned packed=pack_intervals(f,perm,pos,new_tile,largest,requested);
 if(!packed)return 0;
 count=packed>>16;tiles=packed&65535;
 /* tile_pressure already checked every original upload for a
  * matching interval. The survivors are a subset of those uploads.
  * If there is still no room, the caller discards the whole attempt.
  * Do not remap OAM or rebuild a lookup table that cannot be used. */
 if(tiles>=old_total||tiles+requested>f->tile_budget||count>=NATIVE_OBJ_LIMIT)return 0;
 int ordered=1;
 for(unsigned i=0;i<before;i++){
  start[i]=f->uploads[i].tile;
  if(i&&start[i]<start[i-1]+f->uploads[i-1].count)ordered=0;
 }
  uint32_t done[4]={0,0,0,0};
  for(unsigned s=0;s<before;s++){
   if(done[s>>5]&(1u<<(s&31)))continue;
   struct NativeObjectUpload first=f->uploads[s];unsigned i=s;
   for(;;){done[i>>5]|=1u<<(i&31);unsigned j=perm[i];if(j==s){f->uploads[i]=first;break;}f->uploads[i]=f->uploads[j];i=j;}
  }
 for(unsigned i=0;i<before;i++){old_tile[i]=f->uploads[i].tile;old_count[i]=f->uploads[i].count;}
 for(unsigned i=0;i<count;i++){f->uploads[i]=f->uploads[pos[i]];f->uploads[i].tile=new_tile[pos[i]];}
 for(unsigned i=0;i<before;i++)pos[perm[i]]=(uint8_t)i;
 for(unsigned i=0;i<f->count;i++){
  unsigned tile=f->objects[i].attr2&1023;
  if(ordered){
   /* Disjoint increasing intervals: binary search for the last start <= tile. */
   unsigned lo=0,hi=before;
   while(lo<hi){unsigned mid=(lo+hi)/2;if(start[mid]<=tile)lo=mid+1;else hi=mid;}
   if(lo){unsigned j=pos[lo-1];if(tile<old_tile[j]+old_count[j])f->objects[i].attr2=(f->objects[i].attr2&~1023u)|(new_tile[j]+tile-old_tile[j]);}
   continue;
  }
  for(unsigned j=0;j<before;j++)if(tile>=old_tile[j]&&tile<old_tile[j]+old_count[j]){
   f->objects[i].attr2=(f->objects[i].attr2&~1023u)|(new_tile[j]+tile-old_tile[j]);break;
  }
 }
 f->upload_count=count;f->tile_count=tiles;f->tile_compactions++;f->compact_clean=(uint8_t)count;
 for(unsigned i=0;i<256;i++)f->scratch.uploads[i]=0;
 for(unsigned i=0;i<count;i++){
  const struct NativeObjectUpload*u=&f->uploads[i];uintptr_t key=(uintptr_t)u->pixels;unsigned slot=((key>>5)^(key>>13)^u->count)&255;
  while(f->scratch.uploads[slot])slot=(slot+1)&255;f->scratch.uploads[slot]=i+1;
 }
 return tiles<old_total;
}
static int tile_pressure(struct NativeObjectFrame*,const uint8_t*,unsigned);
/* Keep the common tile lookup on the fast bus. Compaction is
 * only needed under pressure and stays in cartridge ROM. */
static __attribute__((section(".iwram.render_hot"),noinline,long_call,optimize("Os"))) int tile_data(struct NativeObjectFrame*f,const uint8_t*p,unsigned n){
 if(!p||!n){fail(f,NOBJ_METADATA);return -1;}
 uintptr_t key=(uintptr_t)p;unsigned slot=((key>>5)^(key>>13)^n)&255;
 while(f->scratch.uploads[slot]){
  unsigned i=f->scratch.uploads[slot]-1;
  if(f->uploads[i].pixels==p&&f->uploads[i].count==n)return f->uploads[i].tile;
  slot=(slot+1)&255;
 }
 if(f->tile_count>f->tile_budget||n>(unsigned)(f->tile_budget-f->tile_count)||f->upload_count==NATIVE_OBJ_LIMIT){
  return tile_pressure(f,p,n);
 }
 unsigned tile=f->tile_count;f->tile_count+=n;
 f->scratch.uploads[slot]=f->upload_count+1;
 f->uploads[f->upload_count++]=(struct NativeObjectUpload){p,tile,n};return (int)tile;
}
static __attribute__((noinline)) int tile_pressure(struct NativeObjectFrame*f,const uint8_t*p,unsigned n){
  for(unsigned i=0;i<f->upload_count;i++){
   int at=contained_tiles(&f->uploads[i],p,n);if(at>=0)return f->uploads[i].tile+(unsigned)at;
  }
  if(compact_tiles(f,n))return tile_data(f,p,n);
  fail(f,NOBJ_TILES);return -1;
}
/* FIX textures are fresh mutable staging. Reindex equal RGB colors into
 * existing actor palette holes without changing any displayed pixel. */
/* v171: ROM. Measured 0.00% in missions (the compact OBJ HUD maps with a
 * fixed bank); its IWRAM bytes now hold the palette memo fast path. */
static __attribute__((optimize("O2"),noinline)) int raw_palette(struct NativeObjectFrame*f,uint8_t*p,unsigned bytes,const uint16_t*colors){
 
 unsigned mask=used(p,bytes);struct NativeObjectPaletteCache*cache=0;
 if(!colors){fail(f,NOBJ_METADATA);return -1;}
 for(unsigned i=0;i<16;i++){
  struct NativeObjectPaletteCache*c=&f->scratch.palettes[i];
  if(!c->valid){if(!cache)cache=c;continue;}
  if(c->source!=colors)continue;cache=c;
  if((mask&~c->mask)||c->bank>=f->palette_count)break;
  unsigned index;for(index=1;index<16;index++)if((mask&(1u<<index))&&(!c->map[index]||f->palettes[c->bank][c->map[index]]!=colors[index]))break;
  if(index<16)break;
  for(unsigned j=0;j<bytes;j++)p[j]=c->map[p[j]&15]|(c->map[p[j]>>4]<<4);
  f->palette_protected|=1u<<c->bank;return c->bank;
 }
 if(!cache)cache=&f->scratch.palettes[((uintptr_t)colors>>5)&15];
 for(unsigned bank=0;bank<f->palette_count;bank++){
  uint16_t candidate[16];for(unsigned j=0;j<16;j++)candidate[j]=f->palettes[bank][j];
  uint8_t map[16]={0};unsigned claimed=f->palette_used[bank],index;
  for(index=1;index<16;index++)if(mask&(1u<<index)){
   unsigned dest=1;for(;dest<16;dest++)if((claimed&(1u<<dest))&&candidate[dest]==colors[index])break;
   if(dest==16){for(dest=1;dest<16&&(claimed&(1u<<dest));dest++){}if(dest==16)break;candidate[dest]=colors[index];claimed|=1u<<dest;}
   map[index]=dest;
  }
  if(index<16)continue;
  memo_count=0;
  for(unsigned j=1;j<16;j++)f->palettes[bank][j]=candidate[j];f->palette_used[bank]=claimed;
  *cache=(struct NativeObjectPaletteCache){.source=colors,.mask=mask,.bank=bank,.valid=1};for(unsigned j=0;j<16;j++)cache->map[j]=map[j];
  for(unsigned j=0;j<bytes;j++)p[j]=map[p[j]&15]|(map[p[j]>>4]<<4);
  f->palette_protected|=1u<<bank;return bank;
 }
 int bank=palette(f,colors,mask);
 if(bank>=0){f->palette_protected|=1u<<bank;*cache=(struct NativeObjectPaletteCache){.source=colors,.mask=mask,.bank=bank,.valid=1};for(unsigned j=0;j<16;j++)cache->map[j]=j;}
 return bank;
}
int native_object_palette_mapping(struct NativeObjectFrame*f,const uint16_t*colors,unsigned mask,uint8_t map[16]){
 if(!f||f->fault||f->ready)return -1;
 for(unsigned j=0;j<16;j++)map[j]=(mask&(1u<<j))?j:0;
 return raw_palette(f,map,16,colors);
}
static int raw(struct NativeObjectFrame*f,uint8_t*p,int x,int y,unsigned w,unsigned h,const uint16_t*colors,unsigned priority,uint32_t order,int fixed_bank){
 static const uint8_t sizes[3][4][2]={{{8,8},{16,16},{32,32},{64,64}},{{16,8},{32,8},{32,16},{64,32}},{{8,16},{8,32},{16,32},{32,64}}};
 if(!f||f->fault||f->ready||priority>3)return fail(f,NOBJ_STATE);
 unsigned shape,size;for(shape=0;shape<3;shape++){for(size=0;size<4;size++)if(sizes[shape][size][0]==w&&sizes[shape][size][1]==h)break;if(size<4)break;}
 if(shape==3)return fail(f,NOBJ_METADATA);
 if(x>=240||y>=160||x+(int)w<=0||y+(int)h<=0)return 1;
 if(f->count==NATIVE_OBJ_LIMIT)return fail(f,NOBJ_CAPACITY);
 int pal;
 if(fixed_bank<=-2){pal=-fixed_bank-2;if((unsigned)pal>=f->palette_count)return fail(f,NOBJ_PALETTES);f->palette_protected|=1u<<pal;}
 else if(fixed_bank>=0){
  if(fixed_bank>=16||!colors)return fail(f,NOBJ_PALETTES);
  pal=fixed_bank;
  memo_count=0;
  if((unsigned)pal>=f->palette_count){if((unsigned)pal!=f->palette_count)return fail(f,NOBJ_PALETTES);f->palette_count++;f->palette_used[pal]=0;}
  f->palette_used[pal]|=used(p,w*h/2);for(unsigned j=0;j<16;j++)f->palettes[pal][j]=colors[j];
  f->palette_protected|=1u<<pal;
 }else pal=raw_palette(f,p,w*h/2,colors);
 if(pal<0)return 0;int tile=tile_data(f,p,w*h/64);if(tile<0)return 0;
 f->objects[f->count++]=(struct NativeObjectEntry){order,((unsigned)y&255)|(shape<<14),((unsigned)x&511)|(size<<14),(unsigned)tile|(priority<<10)|((unsigned)pal<<12)};
 return 1;
}
int native_object_raw(struct NativeObjectFrame*f,uint8_t*p,int x,int y,unsigned w,unsigned h,const uint16_t*colors,unsigned priority,uint32_t order){return raw(f,p,x,y,w,h,colors,priority,order,-1);}
int native_object_raw_fixed(struct NativeObjectFrame*f,uint8_t*p,int x,int y,unsigned w,unsigned h,const uint16_t*colors,unsigned bank){return raw(f,p,x,y,w,h,colors,0,0,(int)bank);}
int native_object_raw_mapped(struct NativeObjectFrame*f,uint8_t*p,int x,int y,unsigned w,unsigned h,unsigned bank){if(bank>=16)return fail(f,NOBJ_PALETTES);return raw(f,p,x,y,w,h,0,0,0,-2-(int)bank);}
static int floor256(int n){return n>=0?n/256:-((-n+255)/256);}
#ifdef ROM_GRAPHICS
#include "../generated/bridge-span.h"
struct BridgeWindow {uint16_t pd; uint8_t range[8];};
_Static_assert(sizeof(struct BridgeWindow)==10,"bridge geometry ABI");
extern const struct BridgeWindow rom_bridge_windows[257];
extern const uint32_t rom_bridge_rows[][64];
static inline unsigned affine_step(unsigned z){return rom_bridge_windows[z].pd;}
static inline const uint8_t *bridge_range(unsigned h,unsigned z){
 return rom_bridge_windows[z].range+(h==64?6:h==32?4:h==16?2:0);
}
#else
static inline unsigned affine_step(unsigned z){return (65536u+z/2)/z;}
#endif
static int matrix(struct NativeObjectFrame*f,unsigned x,unsigned y,unsigned flip){
 int pa=(int)(affine_step(x)),pd=(int)(affine_step(y));
 if(flip&1)pa=-pa;if(flip&2)pd=-pd;
 if(pa< -32768||pa>32767||pd< -32768||pd>32767){fail(f,NOBJ_ZOOM);return -1;}
 for(unsigned i=0;i<f->affine_count;i++)if(f->affine[i][0]==pa&&f->affine[i][1]==pd)return (int)i;
 if(f->affine_count==NATIVE_OBJ_AFFINE_LIMIT){fail(f,NOBJ_ZOOM);return -1;}
 unsigned n=f->affine_count++;f->affine[n][0]=pa;f->affine[n][1]=pd;return (int)n;
}
/* Full-zoom pressure retry: discard whole offscreen texture halves.
 * Vertical halves remain contiguous in GBA 1D tile order. No pixel repack,
 * no missing visible pixels, and no extra OAM entry. */
static void crop_vertical(struct NativeScaledChunk*c,int*y,unsigned flip){
 static const uint8_t sizes[3][4][2]={{{8,8},{16,16},{32,32},{64,64}},{{16,8},{32,8},{32,16},{64,32}},{{8,16},{8,32},{16,32},{32,64}}};
 while(c->height>=16){
  unsigned half=c->height/2,shape,size;int top=*y+(int)half<=0,bottom=*y+(int)half>=160;
  if(!top&&!bottom)return;
  for(shape=0;shape<3;shape++){for(size=0;size<4;size++)if(sizes[shape][size][0]==c->width&&sizes[shape][size][1]==half)break;if(size<4)break;}
  if(shape==3)return;
  if(top!=!!(flip&2))c->byte_offset+=(unsigned)c->width*half/2;
  if(top)*y+=half;c->height=half;c->shape=shape;c->size=size;
 }
}
/* A clipped texture may intersect the viewport only through transparent
 * padding. Reject that empty intersection on the capacity retry, before
 * spending OBJ VRAM/OAM. Test source palette indices (not RGB), preserve
 * both flips, and leave affine sampling on its existing path. */
/* Work in source coordinates. One word holds eight packed pixels.
 * Only the first and last word need masking at the screen edges. */
static inline __attribute__((always_inline)) int row_visible(const uint8_t*p,unsigned width,unsigned sy,unsigned left,unsigned right){
 if(left>=right||right>width)return 0;
 unsigned first=left>>3,last=(right-1)>>3;
 const uint8_t*row=p+(sy>>3)*width*4+(sy&7)*4;
 for(unsigned col=first;col<=last;col++){
  const uint8_t*q=row+col*32;
  uint32_t v=((uintptr_t)q&3)?(uint32_t)q[0]|((uint32_t)q[1]<<8)|((uint32_t)q[2]<<16)|((uint32_t)q[3]<<24):*(const uint32_t*)q;
  if(!v)continue;
  if(col==first)v&=0xffffffffu<<((left&7)*4);
  if(col==last)v&=0xffffffffu>>(((-right)&7)*4);
  if(v)return 1;
 }
 return 0;
}
#ifdef ROM_GRAPHICS
/* Reuse clipped placement decisions across frames and pressure retries.
 * Only immutable ROM bytes and their tile stride affect the opacity test.
 * The source rectangle below already reflects both flips and any crops. */
struct ClipMemo {uint32_t texture,edges;};
static struct ClipMemo clips[16] __attribute__((section(".obj_visibility")));
#endif
static __attribute__((noinline)) int visible_pixels(const struct NativeScaledChunk*c,int x,int y,unsigned flip){
 if(x>=0&&y>=0&&x+(int)c->width<=240&&y+(int)c->height<=160)return 1;
 const uint8_t*p=native_scaled_pixels(c);if(!p)return 1;
 int left=x<0?-x:0,top=y<0?-y:0;
 int right=x+(int)c->width>240?240-x:c->width,bottom=y+(int)c->height>160?160-y:c->height;
 if(flip&1){int old=left;left=c->width-right;right=c->width-old;}
 if(flip&2){int old=top;top=c->height-bottom;bottom=c->height-old;}
#ifdef ROM_GRAPHICS
 if(left>=right||top>=bottom)return 0;
 /* Size is at most 64x64. Each byte stores an inward-facing edge.
  * A visible subrectangle proves visibility of a superset, an empty
  * superset proves emptiness of a subset. The high bit of each byte
  * prevents any borrow between lanes in the containment test. */
 unsigned offset=c->byte_offset;
 struct ClipMemo*slot=&clips[((offset>>5)^(offset>>9)^(offset>>13))&15];
 uint32_t key=(offset<<8)|((unsigned)c->width<<1);
 int cacheable=offset<0x1000000u&&c->width<=64&&c->height<=64;
 uint32_t edges=0;
 if(cacheable){
  edges=left|(top<<8)|((64-right)<<16)|((64-bottom)<<24);
  uint32_t old=slot->texture;
  if((old&~1u)==key){
   uint32_t a=edges,b=slot->edges,high=0x80808080u;
   if(old&1){a=b;b=edges;}
   if((((a|high)-b)&high)==high)return old&1;
  }
 }
#endif
 int sy=top;
 while(sy<bottom&&!row_visible(p,c->width,sy,left,right))sy++;
#ifdef ROM_GRAPHICS
 if(cacheable){slot->edges=edges;slot->texture=key|(sy<bottom);}
#endif
 return sy<bottom;
}
/* Tile-exhaustion-only fallback. Horizontal halves are not contiguous in
 * 1D OBJ memory across tile rows. Keep the original row stride and expose
 * each retained 8px row as a legal OBJ instead of reinterpreting its width.
 * Small savings are not worth increasing OAM pressure. */
static __attribute__((noinline)) unsigned horizontal_span(const struct NativeScaledChunk*c,int x,unsigned*left,unsigned*width){
 unsigned w=c->width,cut=0;
 while(w>=16){unsigned half=w/2;if(x+(int)half<=0){cut+=half;x+=half;w=half;}else if(x+(int)half>=240)w=half;else break;}
 if((c->width-w)*c->height/64<16)return 1;
 *left=cut;*width=w;return c->height/8;
}
/* Pressure-only exact sampling for unit-X bridge textures. Affine canvas
 * bounds can touch the viewport even when every sampled texel is transparent.
 * Such chunks need neither OAM nor a full texture upload. */
static __attribute__((noinline)) int bridge_visible_pixels(const struct NativeScaledChunk*c,int x,int y,unsigned zy,unsigned chunk){
 unsigned pd=affine_step(zy);
 int left=x<0?-x:0,right=x+c->width>240?240-x:c->width;
 int top=y<0?-y:0,bottom=y+c->height>160?160-y:c->height;
#ifdef ROM_GRAPHICS
 if(chunk>=BRIDGE_FIRST_CHUNK && chunk<BRIDGE_END_CHUNK){
 const uint8_t*range=bridge_range(c->height,zy);
 if(top<range[0])top=range[0];
 if(bottom>range[1])bottom=range[1];
 const uint32_t*mask=rom_bridge_rows[chunk-BRIDGE_FIRST_CHUNK];
 uint32_t bits=(~0u<<left)&(~0u>>(32-right));
 int pos=(top-(int)c->height/2)*(int)pd+(int)c->height*128;
 for(int dy=top;dy<bottom;dy++,pos+=pd)
  if(mask[(unsigned)pos>>8]&bits)return 1;
 return 0;
 }
#endif
 (void)chunk;
 const uint8_t*p=native_scaled_pixels(c);
 for(int dy=top;dy<bottom;dy++){
  int sy=floor256(((dy-(int)c->height/2)*(int)pd)+(int)c->height*128);
  if(sy<0||sy>=c->height)continue;
  if(row_visible(p,c->width,sy,left,right))return 1;
 }
 return 0;
}
/* Under pressure, rasterize a shrinking unit-X bridge exactly as the GBA
 * affine sampler would. Reuse unused FIX staging, then emit a smaller normal
 * OBJ. No extra permanent pixel buffer and no approximation of source rows. */
static __attribute__((noinline)) const uint8_t*bridge_rasterize(struct NativeObjectFrame*f,struct NativeScaledChunk*c,const uint8_t*src,int*y,unsigned zy){
 if(!bridge_scratch)return 0;
 /* The source interval is monotone. Clip its ends once rather
  * than testing every row again during a dense-layout retry. */
 int pd=(int)(affine_step(zy)),first=*y<0?-*y:0,last=c->height-1;
 if(last>=160-*y)last=159-*y;
 int bias=(int)c->height*128-((int)c->height/2)*pd;
#ifdef ROM_GRAPHICS
 const uint8_t*range=bridge_range(c->height,zy);
 if(first<range[0])first=range[0];
 if(last>=range[1])last=range[1]-1;
#else
 while(first<=last&&first*pd+bias<0)first++;
 while(last>=first&&last*pd+bias>=(int)c->height*256)last--;
#endif
 if(first>last)return 0;
 unsigned h=8;while(h<(unsigned)(last-first+1))h*=2;
 if(h>=c->height)return 0;
 static const uint8_t sizes[3][4][2]={{{8,8},{16,16},{32,32},{64,64}},{{16,8},{32,8},{32,16},{64,32}},{{8,16},{8,32},{16,32},{32,64}}};
 unsigned shape,size;
 if(c->width==32){
  shape=h!=32;size=h==8?1:2;
 }else{
  for(shape=0;shape<3;shape++){for(size=0;size<4;size++)if(sizes[shape][size][0]==c->width&&sizes[shape][size][1]==h)break;if(size<4)break;}
  if(shape==3)return 0;
 }
 unsigned bytes=c->width*h/2;if(bytes>bridge_capacity-bridge_used)return 0;
 uint8_t*dst=bridge_scratch+bridge_used;bridge_used+=bytes;
 /* Write each 4bpp row once, including the transparent tail. */
 unsigned stride=c->width*4u;
 int pos=first*pd+bias;
 if(c->width==32){
  /* Four 8x8 tiles per row. Keep the exact sampler used by the generic path. */
  unsigned rows=(unsigned)(last-first+1);
  uint32_t*out=(uint32_t*)dst;
  for(unsigned ty=0;ty<rows;ty++,pos+=pd){
   unsigned sy=(unsigned)pos>>8;
   const uint32_t*in=(const uint32_t*)src+((sy&~7u)<<2)+(sy&7);
   out[0]=in[0];out[8]=in[8];out[16]=in[16];out[24]=in[24];
   out++;if((ty&7)==7)out+=24;
  }
  for(unsigned ty=rows;ty<h;ty++){
   out[0]=0;out[8]=0;out[16]=0;out[24]=0;
   out++;if((ty&7)==7)out+=24;
  }
 }else for(unsigned ty=0;ty<h;ty++,pos+=pd){
  uint32_t*out=(uint32_t*)(dst+(ty>>3)*stride+(ty&7)*4);
  if(ty>(unsigned)(last-first)){
   for(unsigned bx=0;bx<c->width;bx+=8)out[bx]=0;
  }else{
   unsigned sy=(unsigned)pos>>8;
   const uint32_t*in=(const uint32_t*)(src+(sy>>3)*stride+(sy&7)*4);
   for(unsigned bx=0;bx<c->width;bx+=8)out[bx]=in[bx];
  }
 }
 *y+=first;c->height=h;c->shape=shape;c->size=size;f->mutable_generation=0;
 return dst;
}
#ifdef ROM_GRAPHICS
/* The horizontal bridge tables have unit X, no flip and no slicing.
 * Keep the general allocator and palette rules. All chunks share one
 * vertical matrix. Only a clipped or shrinking texture may need a copy. */
static __attribute__((noinline)) int bridge_map(struct NativeObjectFrame*f,
 const struct NativeScaledMap*m,const struct NativeObjectPlacement*p,int sx,int sy,unsigned zy){
 int pal=-1,mat=-1;unsigned colors=0;
 const unsigned pd=affine_step(zy);
 for(unsigned i=m->first_chunk,end=i+m->count;i<end;i++){
  const struct NativeScaledChunk*c=rom_chunks+i;
  int x=sx+c->x,half=c->height/2;
  int y=sy+(((c->y+half)*(int)zy)>>8)-half;
  if(x>=240||x+c->width<=0||y>=160||y+c->height<=0)continue;
  if(!bridge_visible_pixels(c,x,y,zy,i))continue;
  if(f->count==NATIVE_OBJ_LIMIT)return fail(f,NOBJ_CAPACITY);
  unsigned needed=rom_placement[i].colors;
  if(pal<0||(needed&~colors)){
   int prev=pal;pal=palette(f,p->palette,needed);if(pal<0)return 0;
   colors=prev==pal?colors|needed:needed;
  }
  const uint8_t*texture=native_scaled_sprite_pixels+c->byte_offset;
  const uint8_t*range=bridge_range(c->height,zy);
  int first=y<0&&-y>range[0]?-y:range[0];
  int stop=160-y<range[1]?160-y:range[1];
  int affine=1;struct NativeScaledChunk raster;
  if(stop-first<=half&&bridge_scratch){
   raster=*c;
   const uint8_t*baked=bridge_rasterize(f,&raster,texture,&y,zy);
   if(baked){texture=baked;c=&raster;affine=0;}
  }
  unsigned tiles=c->width*c->height/64;
  if(y+c->height>160){
   int last=159-y;
   if(affine)last=(((last-half)*(int)pd)>>8)+half;
   if(last>=0&&last<c->height)tiles=((unsigned)last/8+1)*(c->width/8);
  }
  int tile=tile_data(f,texture,tiles);if(tile<0)return 0;
  if(affine&&mat<0){mat=matrix(f,256,zy,0);if(mat<0)return 0;}
  struct NativeObjectEntry*o=&f->objects[f->count++];o->order=p->order;
  o->attr0=((unsigned)y&255)|((unsigned)c->shape<<14)|(affine?256:0);
  o->attr1=((unsigned)x&511)|(affine?((unsigned)mat<<9):0)|((unsigned)c->size<<14);
  o->attr2=(unsigned)tile|((unsigned)p->priority<<10)|((unsigned)pal<<12);
 }
 return 1;
}

/* Dense non-affine maps only need crop and opacity work at the edges.
 * Keep the original upload order, including horizontal row cuts. */
static __attribute__((noinline)) int dense_map(struct NativeObjectFrame*f,
 const struct NativeScaledMap*m,const struct NativeObjectPlacement*p,int sx,int sy){
 int pal=-1;unsigned colors=0;
 for(unsigned i=m->first_chunk,end=i+m->count;i<end;i++){
  const struct NativeScaledChunk*c=&rom_chunks[i];
  const struct RomPlacement*r=&rom_placement[i];
  int x=sx+((p->flip&1)?r->flip_x:c->x),y=sy+((p->flip&2)?r->flip_y:c->y);
  if(x>=240||y>=160||x+c->width<=0||y+c->height<=0)continue;
  if(x>=0&&y>=0&&x+c->width<=240&&y+c->height<=160){
   if(f->count==NATIVE_OBJ_LIMIT)return fail(f,NOBJ_CAPACITY);
   unsigned needed=r->colors;
   if(pal<0||(needed&~colors)){
    int prev=pal;pal=palette(f,p->palette,needed);if(pal<0)return 0;
    colors=prev==pal?colors|needed:needed;
   }
   int tile=tile_data(f,native_scaled_sprite_pixels+c->byte_offset,(unsigned)c->width*c->height/64);
   if(tile<0)return 0;
   struct NativeObjectEntry*o=&f->objects[f->count++];o->order=p->order;
   o->attr0=(unsigned)y|((unsigned)r->attr0_hi<<8);
   o->attr1=(unsigned)x|(p->flip<<12)|((unsigned)r->attr1_hi<<8);
   o->attr2=(unsigned)tile|(p->priority<<10)|((unsigned)pal<<12);
   continue;
  }
  struct NativeScaledChunk cropped;
  unsigned rows=1,left=0,width=c->width;
  {
   if(y<0||y+c->height>160){cropped=*c;crop_vertical(&cropped,&y,p->flip);c=&cropped;}
   if(!visible_pixels(c,x,y,p->flip))continue;
   if(x<0||x+c->width>240){
    if(f->dense_layout&2)rows=horizontal_span(c,x,&left,&width);
    else if(f->dense_layout==5&&width>=32){
     unsigned cut=0,span=width;horizontal_span(c,x,&cut,&span);
     if(span!=width)f->dense_layout|=8;
    }
   }
  }
  for(unsigned row=0;row<rows;row++){
   int ox=x,oy=y;const struct NativeScaledChunk*d=c;
   struct NativeScaledChunk part;
   if(width!=c->width){
    unsigned u=(p->flip&1)?c->width-left-width:left;
    unsigned v=(p->flip&2)?c->height-8-row*8:row*8;
    part=*c;part.byte_offset+=v*c->width/2+u*4;
    part.width=width;part.height=8;part.shape=width!=8;part.size=width==32;
    ox+=left;oy+=row*8;d=&part;
    if(!visible_pixels(d,ox,oy,p->flip))continue;
   }
   if(f->count==NATIVE_OBJ_LIMIT)return fail(f,NOBJ_CAPACITY);
   unsigned needed=r->colors;
   if(pal<0||(needed&~colors)){
    int prev=pal;pal=palette(f,p->palette,needed);if(pal<0)return 0;
    colors=prev==pal?colors|needed:needed;
   }
   unsigned tiles=d->width*d->height/64;
   if(!p->flip&&oy+d->height>160)tiles=((159-oy)/8+1)*(d->width/8);
   int tile=tile_data(f,native_scaled_sprite_pixels+d->byte_offset,tiles);if(tile<0)return 0;
   struct NativeObjectEntry*o=&f->objects[f->count++];o->order=p->order;
   o->attr0=((unsigned)oy&255)|(d->shape<<14);
   o->attr1=((unsigned)ox&511)|(p->flip<<12)|(d->size<<14);
   o->attr2=(unsigned)tile|(p->priority<<10)|((unsigned)pal<<12);
  }
 }
 return 1;
}
#endif
#ifdef ROM_GRAPHICS
/* Map 9100 has two immutable, unflipped ROM layouts. Once the whole
 * width fits, only screen Y affects the visible chunks and their crop.
 * Cache height and shape, never the live palette, tile slot or priority.
 * Slots are keyed by Y. Zero is invalid, since the fast path starts at 52. */
static uint8_t hull_plan[24];
static __attribute__((noinline)) int hull_map(struct NativeObjectFrame*f,
 const struct NativeScaledMap*m,const struct NativeObjectPlacement*p,int sx,int sy){
 uint8_t*plan=hull_plan+(m->count==5?18:0);
 if(plan[0]!=sy){
  for(unsigned n=0;n<m->count;n++){
   const struct NativeScaledChunk*src=rom_chunks+m->first_chunk+n;
   int y=sy+src->y;
   if(sx+src->x<0||sx+src->x+src->width>240||y<0){
    plan[0]=0;return dense_map(f,m,p,sx,sy);
   }
   struct NativeScaledChunk c=*src;
   plan[n+1]=0;
   if(y>=160)continue;
   if(y+c.height>160){
    crop_vertical(&c,&y,0);
    if(!visible_pixels(&c,sx+c.x,y,0))continue;
   }
   plan[n+1]=(c.height<<1)|(c.shape<<2)|c.size;
  }
  plan[0]=sy;
 }
 int pal=-1;unsigned colors=0;
 for(unsigned n=0;n<m->count;n++){
  unsigned bits=plan[n+1];if(!bits)continue;
  unsigned i=m->first_chunk+n;
  const struct NativeScaledChunk*c=rom_chunks+i;
  int x=sx+c->x,y=sy+c->y;
  if(f->count==NATIVE_OBJ_LIMIT)return fail(f,NOBJ_CAPACITY);
  unsigned needed=rom_placement[i].colors;
  if(pal<0||(needed&~colors)){
   int prev=pal;pal=palette(f,p->palette,needed);if(pal<0)return 0;
   colors=prev==pal?colors|needed:needed;
  }
  unsigned rows=bits>>4;
  if(rows>(unsigned)(159-y)/8+1)rows=(159-y)/8+1;
  int tile=tile_data(f,native_scaled_sprite_pixels+c->byte_offset,rows*(c->width/8));if(tile<0)return 0;
  struct NativeObjectEntry*o=&f->objects[f->count++];o->order=p->order;
  o->attr0=(unsigned)y|((bits&12)<<12);
  o->attr1=(unsigned)x|((bits&3)<<14);
  o->attr2=(unsigned)tile|(p->priority<<10)|((unsigned)pal<<12);
 }
 return 1;
}
#endif
static __attribute__((noinline)) int flexible_map(struct NativeObjectFrame*f,unsigned id,const struct NativeObjectPlacement*p){
 if(!f||!p)return 0;if(f->fault||f->ready)return fail(f,NOBJ_STATE);
 const struct NativeScaledMap*m=f->dense_layout&&p->zoom_x==255&&p->zoom_y==255?
  ((f->dense_layout&4)&&id==9100?native_scaled_map(id):native_scaled_dense_map(id)):native_scaled_zoom_map(id,p->zoom_x,p->zoom_y);if(f->dense_layout&&p->zoom_x==255&&p->zoom_y>=2&&p->zoom_y<255){
  const struct NativeScaledMap*bridge=native_scaled_bridge_map(id);if(bridge)m=bridge;
 }if(!m)return fail(f,NOBJ_METADATA);
 if(p->flip>3||p->priority>3||p->x<-32768||p->x>32767||p->y<-32768||p->y>32767)return fail(f,NOBJ_METADATA);
 /* Layout 5 and 3 share the same prefix until map 9100 or a
  * horizontal cut. Bit 3 disallows taking a later checkpoint. */
 if(f->dense_layout==5&&id==9100)f->dense_layout|=8;
 /* The two smallest ratios are already baked along the selected axes. */
 unsigned zx=p->zoom_x<2?256:(unsigned)p->zoom_x+1,zy=p->zoom_y<2?256:(unsigned)p->zoom_y+1;
 int affine=zx!=256||zy!=256;
 /* All source zooms shrink. A double-size affine canvas wastes scanline
  * cycles on transparent margins. Retain it only for the -1:1 axis whose
  * source pixel zero lies one pixel beyond the normal affine rectangle. */
 int doubled=affine&&(((p->flip&1)&&zx==256)||((p->flip&2)&&zy==256));
 int sx=native_screen_x(p->x),sy=native_screen_y(p->y),pal=-1,mat=-1;unsigned palette_mask=0;
#ifdef ROM_GRAPHICS
 if(id==9100&&p->zoom_x==255&&p->zoom_y==255&&!p->flip&&f->dense_layout&&
    sx>=0&&sx<=114&&sy>=52&&sy<256&&(m->count==5||m->count==17))
  return hull_map(f,m,p,sx,sy);
 if(!affine&&f->dense_layout)return dense_map(f,m,p,sx,sy);
 if(affine&&!p->flip&&f->dense_layout&&p->zoom_x==255&&(id==9153||id==9154))
  return bridge_map(f,m,p,sx,sy,zy);
#endif
 /* Ordinary pre-scaled ROM chunks need neither affine slicing nor the
  * capacity-recovery crop path. Avoid copying chunk metadata twice and
  * entering the nested slice/row loops for every visible object. */
 if(!affine&&!f->dense_layout){
  for(unsigned i=0;i<m->count;i++){
#ifdef ROM_GRAPHICS
   const struct RomPlacement*r=&rom_placement[m->first_chunk+i];
   const struct NativeScaledChunk*c=&rom_chunks[m->first_chunk+i];
   int x=sx+((p->flip&1)?r->flip_x:c->x);
   int y=sy+((p->flip&2)?r->flip_y:c->y);
#else
   const struct NativeScaledChunk*c=native_scaled_chunk(m->first_chunk+i);
   if(!c)return fail(f,NOBJ_METADATA);
   int x=sx+((p->flip&1)?-c->x-c->width:c->x);
   int y=sy+((p->flip&2)?-c->y-c->height:c->y);
#endif
   if(x>=240||y>=160||x+(int)c->width<=0||y+(int)c->height<=0)continue;
   if(f->count==NATIVE_OBJ_LIMIT)return fail(f,NOBJ_CAPACITY);
#ifdef ROM_GRAPHICS
   unsigned needed=r->colors;
   const uint8_t*pixels=native_scaled_sprite_pixels+c->byte_offset;
   unsigned attr0=r->attr0_hi<<8,attr1=r->attr1_hi<<8;
#else
   const uint16_t*mask=native_chunk_masks[m->first_chunk+i];unsigned needed=mask[0]|mask[1];
   const uint8_t*pixels=native_scaled_pixels(c);
   unsigned attr0=(unsigned)c->shape<<14,attr1=(unsigned)c->size<<14;
#endif
   if(pal<0||(needed&~palette_mask)){int previous=pal;pal=palette(f,p->palette,needed);if(pal<0)return 0;palette_mask=previous==pal?palette_mask|needed:needed;}
   int tile=tile_data(f,pixels,(unsigned)c->width*c->height/64);if(tile<0)return 0;
   struct NativeObjectEntry*o=&f->objects[f->count++];o->order=p->order;
   o->attr0=((unsigned)y&255)|attr0;
   o->attr1=((unsigned)x&511)|((unsigned)p->flip<<12)|attr1;
   o->attr2=(unsigned)tile|((unsigned)p->priority<<10)|((unsigned)pal<<12);
  }
  return 1;
 }
 for(unsigned i=0;i<m->count;i++){
  const struct NativeScaledChunk*base=native_scaled_chunk(m->first_chunk+i);if(!base)return fail(f,NOBJ_METADATA);
  /* Only a double-size 64px texture has the 128px Y-wrap problem.
   * Normal affine bounds keep one texture and one sampling origin. */
  unsigned slices=doubled&&base->height==64?2:1;
  for(unsigned slice=0;slice<slices;slice++){
  struct NativeScaledChunk chunk=*base;struct NativeScaledChunk*c=&chunk;
  if(slices==2){c->height=32;c->y+=slice*32;c->byte_offset+=slice*(unsigned)c->width*16;
   c->shape=c->width==64?1:0;c->size=c->width==64?3:2;}
  int x,y,bw=c->width,bh=c->height;
  if(affine){
   int cx=c->width/2,cy=c->height/2;
   int px=(p->flip&1)?-c->x-cx-1:c->x+cx,py=(p->flip&2)?-c->y-cy-1:c->y+cy;
   if(doubled){bw*=2;bh*=2;}
   x=sx+floor256(px*(int)zx)-bw/2;y=sy+floor256(py*(int)zy)-bh/2;
  }else{x=sx+((p->flip&1)?-c->x-c->width:c->x);y=sy+((p->flip&2)?-c->y-c->height:c->y);}
  if(x>=NATIVE_DISPLAY_WIDTH||y>=NATIVE_DISPLAY_HEIGHT||x+bw<=0||y+bh<=0)continue;
  if(f->dense_layout&&affine&&!p->flip&&zx==256&&(id==9153||id==9154)&&!bridge_visible_pixels(c,x,y,zy,m->first_chunk+i))continue;
  if(f->dense_layout&&!affine)crop_vertical(c,&y,p->flip);
  if(f->dense_layout&&!affine&&!visible_pixels(c,x,y,p->flip))continue;
  unsigned left=0,width=c->width,rows=1;
  if((f->dense_layout&2)&&!affine)rows=horizontal_span(c,x,&left,&width);
  if(f->dense_layout==5&&!affine&&c->width>=32&&
     (x+(int)c->width/2<=0||x+(int)c->width/2>=240)){
   unsigned cut=0,span=c->width;
   horizontal_span(c,x,&cut,&span);
   if(span!=c->width)f->dense_layout|=8;
  }
  struct NativeScaledChunk whole=*c;int first_x=x,first_y=y;
  for(unsigned row=0;row<rows;row++){
  *c=whole;x=first_x;y=first_y;
  if(width!=whole.width){
   unsigned source_x=(p->flip&1)?whole.width-left-width:left;
   unsigned source_y=(p->flip&2)?whole.height-8-row*8:row*8;
   c->byte_offset+=source_y*whole.width/2+source_x*4;
   c->width=width;c->height=8;c->shape=width==8?0:1;c->size=width==32?1:0;
   x+=left;y+=row*8;
   if(!visible_pixels(c,x,y,p->flip))continue;
  }
  if(f->count==NATIVE_OBJ_LIMIT)return fail(f,NOBJ_CAPACITY);
  const uint16_t*mask=native_chunk_masks[m->first_chunk+i];
  unsigned needed=slices==2?mask[slice]:mask[0]|mask[1];
  if(pal<0||(needed&~palette_mask)){int previous=pal;pal=palette(f,p->palette,needed);if(pal<0)return 0;palette_mask=previous==pal?palette_mask|needed:needed;}
  const uint8_t*texture=native_scaled_pixels(c);int draw_affine=affine;
  if(affine&&!p->flip&&zx==256&&(id==9153||id==9154)){
   const uint8_t*baked=bridge_rasterize(f,c,texture,&y,zy);
   if(baked){texture=baked;draw_affine=0;}
  }
  unsigned texture_tiles=(unsigned)c->width*c->height/64;
  /* Bottom clipping: hardware never samples the invisible trailing tile
   * rows. Keep the original OBJ shape, matrix and texture origin. Only its
   * upload/allocation prefix shrinks; no visible texel changes. */
  if(f->dense_layout&&!p->flip&&!doubled&&y+c->height>160){
   int last=159-y;
   if(draw_affine)last=floor256((last-(int)c->height/2)*(int)(affine_step(zy))+(int)c->height*128);
   if(last>=0&&last<c->height){unsigned prefix=((unsigned)last/8+1)*(c->width/8);if(prefix<texture_tiles)texture_tiles=prefix;}
  }
  int tile=tile_data(f,texture,texture_tiles);if(tile<0)return 0;
  if(draw_affine&&mat<0){mat=matrix(f,zx,zy,p->flip);if(mat<0)return 0;}
  struct NativeObjectEntry*o=&f->objects[f->count++];o->order=p->order;
  o->attr0=((unsigned)y&255)|((unsigned)c->shape<<14)|(draw_affine?(doubled?0x0300:0x0100):0);
  o->attr1=((unsigned)x&511)|(draw_affine?((unsigned)mat<<9):((unsigned)p->flip<<12))|((unsigned)c->size<<14);
  o->attr2=(unsigned)tile|((unsigned)p->priority<<10)|((unsigned)pal<<12);
  }
  }
 }
 return 1;
}
/* Isolate the high-frequency 1:1 source placement. The affine path
 * needs slice, crop and bridge state. Keeping it out of the hot call
 * leaves registers available for the ROM pointers and the palette. */
/* Runs in resident fast RAM in all presentations, outside the overlays. */
#if defined(__arm__)
__attribute__((section(".iwram.gameplay"),noinline,long_call))
#endif
int native_object_map(struct NativeObjectFrame*f,unsigned id,const struct NativeObjectPlacement*p){
#ifdef ROM_GRAPHICS
 if(!f||!p)return 0;
 if(!f->dense_layout&&p->zoom_x==255&&p->zoom_y==255){
  if(f->fault||f->ready)return fail(f,NOBJ_STATE);
  const struct NativeScaledMap*m=native_scaled_map(id);
  unsigned flip=p->flip;
  if(!m||flip>3||p->priority>3||(unsigned)p->x+32768u>=65536u||(unsigned)p->y+32768u>=65536u)return fail(f,NOBJ_METADATA);
  int sx=native_screen_x(p->x),sy=native_screen_y(p->y);
  unsigned first=m->first_chunk;
  const struct NativeScaledChunk*c=rom_chunks+first,*end=c+m->count;
  const struct RomPlacement*r=rom_placement+first;
  int pal=-1;unsigned mask=0;
  for(;c!=end;c++,r++){
   int x=sx+((flip&1)?r->flip_x:c->x);
   if(x>=240||x+c->width<=0)continue;
   int y=sy+((flip&2)?r->flip_y:c->y);
   if(y>=160||y+c->height<=0)continue;
   if(f->count==NATIVE_OBJ_LIMIT)return fail(f,NOBJ_CAPACITY);
   unsigned needed=r->colors;
   if(pal<0||(needed&~mask)){
    int old=pal;pal=palette(f,p->palette,needed);if(pal<0)return 0;
    mask=old==pal?mask|needed:needed;
   }
   int tile=tile_data(f,native_scaled_sprite_pixels+c->byte_offset,(unsigned)c->width*c->height/64);
   if(tile<0)return 0;
   struct NativeObjectEntry*o=&f->objects[f->count++];
   o->order=p->order;
   o->attr0=((unsigned)y&255)|((unsigned)r->attr0_hi<<8);
   o->attr1=((unsigned)x&511)|(flip<<12)|((unsigned)r->attr1_hi<<8);
   o->attr2=(unsigned)tile|((unsigned)p->priority<<10)|((unsigned)pal<<12);
  }
  return 1;
 }
#endif
 return flexible_map(f,id,p);
}
int native_object_approved(struct NativeObjectFrame*f,const uint8_t*pixels,const struct NativeObjectPlacement*p){
 if(!f||!p||!pixels||f->fault||f->ready||p->zoom_x<2||p->zoom_y<2)return fail(f,NOBJ_STATE);
 unsigned zx=(unsigned)p->zoom_x+1,zy=(unsigned)p->zoom_y+1;
 int affine=zx!=256||zy!=256,sx=native_screen_x(p->x),sy=native_screen_y(p->y),pal=-1,mat=-1;
 int doubled=affine&&(((p->flip&1)&&zx==256)||((p->flip&2)&&zy==256));
 unsigned slices=doubled?2:1;
 for(unsigned slice=0;slice<slices;slice++){
  int cx=-32,cy=-56+(int)slice*32,w=64,h=doubled?32:64,x,y,bw=w,bh=h;
  if(affine){int mx=(p->flip&1)?-cx-w/2-1:cx+w/2,my=(p->flip&2)?-cy-h/2-1:cy+h/2;if(doubled){bw*=2;bh*=2;}x=sx+floor256(mx*(int)zx)-bw/2;y=sy+floor256(my*(int)zy)-bh/2;}
  else{x=sx+((p->flip&1)?-cx-w:cx);y=sy+((p->flip&2)?-cy-h:cy);}
  if(x>=240||y>=160||x+bw<=0||y+bh<=0)continue;
  if(f->count==NATIVE_OBJ_LIMIT)return fail(f,NOBJ_CAPACITY);
  if(pal<0){
   uintptr_t offset=(uintptr_t)pixels-(uintptr_t)native_approved_player_pixels;
   if(offset>=35u*2048||(offset&2047))return fail(f,NOBJ_METADATA);
   const uint16_t*m=native_player_masks[offset/2048];
   pal=palette(f,p->palette,m[0]|m[1]);if(pal<0)return 0;
  }
  int tile=tile_data(f,pixels+slice*1024,w*h/64);if(tile<0)return 0;
  if(affine&&mat<0){mat=matrix(f,zx,zy,p->flip);if(mat<0)return 0;}
  f->objects[f->count++]=(struct NativeObjectEntry){p->order,((unsigned)y&255)|(affine?(doubled?0x4300:0x0100):0),((unsigned)x&511)|(affine?((unsigned)mat<<9):((unsigned)p->flip<<12))|0xc000,(unsigned)tile|((unsigned)p->priority<<10)|((unsigned)pal<<12)};
 }
 return 1;
}
struct DrawContext {struct NativeObjectFrame*frame;NativeObjectPartResolver resolve;void*context;};
static int part(void*ctx,const struct NativeDrawPart*p,const struct NativeScaledMap*m){
 (void)m;struct DrawContext*c=ctx;struct NativeObjectPlacement out={0};
 if(!c->resolve(c->context,p,&out))return fail(c->frame,NOBJ_METADATA);
 return native_object_map(c->frame,p->map,&out);
}
int native_object_drawing(struct NativeObjectFrame*f,const struct Animation*a,NativeObjectPartResolver resolve,void*ctx){
 if(!f||!resolve)return fail(f,NOBJ_METADATA);struct DrawContext c={f,resolve,ctx};
 if(!native_scaled_drawing_visit(a,part,&c))return fail(f,NOBJ_METADATA);return 1;
}
__attribute__((section(".iwram.render_hot"),noinline,long_call,optimize("O2"))) int native_object_finish(struct NativeObjectFrame*f){
 if(!f||f->fault||f->ready)return fail(f,NOBJ_STATE);
 /* A map emits consecutive chunks with the same order. Stable-sort
  * one [first,end) pair per run, including zero-order HUD runs. No
  * gameplay or residency code reads the order of objects[] afterwards:
  * only the hardware table needs to be emitted in priority order. */
 uint16_t*a=f->sort_runs,*b=a+NATIVE_OBJ_LIMIT;
 unsigned runs=0;
 for(unsigned i=0;i<f->count;){
  unsigned start=i++,key=f->objects[start].order;
  while(i<f->count&&f->objects[i].order==key)i++;
  unsigned j=runs++;
  while((j&3u)&&f->objects[a[j-1]&255].order>key){
   a[j]=a[j-1];j--;
  }
  a[j]=start|(i<<8);
 }
 for(unsigned width=4;width<runs;width*=2){
  for(unsigned start=0;start<runs;start+=width*2){
   unsigned middle=start+width,end=middle+width;
   if(middle>runs)middle=runs;if(end>runs)end=runs;
   unsigned left=start,right=middle,at=start;
   while(left<middle&&right<end){
    unsigned l=a[left],r=a[right];
    if(f->objects[l&255].order<=f->objects[r&255].order){b[at++]=l;left++;}
    else{b[at++]=r;right++;}
   }
   while(left<middle)b[at++]=a[left++];
   while(right<end)b[at++]=a[right++];
  }
  uint16_t*swap=a;a=b;b=swap;
 }
 /* Keep the sorted descriptors at the very end of OAM scratch. With
  * r descriptors still unread, at most 128-r entries have been written:
  * 8*(128-r) <= 1024-2*r. Consume each pair before writing its run. */
 uint16_t*tail=f->sort_runs+4*NATIVE_OBJ_LIMIT-runs;
 for(unsigned i=0;i<runs;i++)tail[i]=a[i];
 unsigned out=0;
 for(unsigned i=0;i<runs;i++){
  unsigned pair=tail[i];
  for(unsigned j=pair&255;j<(pair>>8);j++){
   const struct NativeObjectEntry*e=f->objects+j;
   f->oam[out][0]=e->attr0;f->oam[out][1]=e->attr1;
   f->oam[out][2]=e->attr2;f->oam[out][3]=0;out++;
  }
 }
 for(;out<NATIVE_OBJ_LIMIT;out++){
  f->oam[out][0]=0x200;f->oam[out][1]=0;
  f->oam[out][2]=0;f->oam[out][3]=0;
 }
 for(unsigned i=0;i<f->affine_count;i++){
  f->oam[i*4][3]=(uint16_t)f->affine[i][0];f->oam[i*4+1][3]=0;
  f->oam[i*4+2][3]=0;f->oam[i*4+3][3]=(uint16_t)f->affine[i][1];
 }
 f->ready=1;return 1;
}
