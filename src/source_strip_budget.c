#include "source_strip_budget.h"
#include "../generated/drawing-data.h"
#include "../generated/strip-plans.inc"
static int fault(struct NativeSourceStripBudget*q){if(q)q->fault=1;return -1;}
static int floor256(int32_t n){return n>=0?n/256:-((-n+255)/256);}
void native_source_strips_begin(struct NativeSourceStripBudget*q){if(q)*q=(struct NativeSourceStripBudget){0};}
/* The full-scale lookup is hot. Keep only the uncommon zoom
 * traversal in ROM, outside the shared IWRAM budget. */
static __attribute__((noinline)) int zoom_strips(struct NativeSourceStripBudget*q,unsigned id,const struct NativeObjectPlacement*p,int forced){
 const struct NativeDrawMap*m=&native_draw_maps[id];unsigned before=q->records;
 if(!m->count||m->first_piece+m->count>NATIVE_DRAW_PIECE_COUNT)return fault(q);
 for(unsigned i=0;i<m->count;i++){
  const struct NativeDrawPiece*c=&native_draw_pieces[m->first_piece+i];
  if(!c->width||!c->height||c->height>32)return fault(q);
  /*05AB34/05AE00 NOT.W precedes scaling; reflected X increments its
   * fraction while ordinary X subtracts it. Zero-width columns vanish. */
  int offset=(p->flip&1)?(int16_t)(uint16_t)~c->x:c->x;
  int32_t product=(int32_t)offset*((int32_t)p->zoom_x+1);
  uint16_t x=(uint16_t)(p->x+floor256(product));
  unsigned fraction=(uint8_t)product,deduct=(15-(p->zoom_x&15))*16;
  for(unsigned col=0;col<c->width;col++){
   unsigned width=(p->zoom_x>>4)+1;
   if(p->flip&1){unsigned sum=fraction+deduct;width-=sum>255;fraction=(uint8_t)sum;}
   else{width-=fraction<deduct;fraction=(uint8_t)(fraction-deduct);}
   if(!width)continue;
   if(p->flip&1)x=(uint16_t)(x-width);
   unsigned wrapped=x&511;
   /* Original packed comparisons:A000 <= X<<7|rows < F800 is rejected.
    * The left margin is16 even for a narrower zoomed strip. */
   if(wrapped<320||wrapped>=496){
    q->records++;q->strips[forced!=0]++;
    if(q->records==380)goto done;
   }
   if(!(p->flip&1))x=(uint16_t)(x+width);
  }
 }
done:
 if(q->records==before){q->empty_maps++;return 0;}
 q->keys++;return 1;
}
__attribute__((section(".iwram.render_hot"),noinline,long_call,optimize("Os"))) int native_source_strips_map(struct NativeSourceStripBudget*q,unsigned id,const struct NativeObjectPlacement*p,int forced){
 if(!q||q->fault||!p||id>=NATIVE_DRAW_MAP_COUNT||p->flip>3)return fault(q);
 /*05A9E6 performs these admission checks before inspecting any map piece. */
 if(q->records>=380){q->record_drops++;return 0;}
 if(q->keys>=210){q->key_drops++;return 0;}
 if(p->zoom_x==255){
  unsigned x=(unsigned)p->x&511;
  /* Three authored credit cards are appended after strip plans are
   * compiled. R36 reads zero padding for them. Preserve plan 0 explicitly
   * without depending on the neighbouring ROM object's contents. */
  unsigned plan=id<sizeof strip_plan_ids/sizeof strip_plan_ids[0]?strip_plan_ids[id]:0;
  unsigned row=strip_plans[plan][((p->flip&1)<<4)|(x&15)];
  unsigned admitted=strip_rows[row][x>>4];
  if(!admitted){q->empty_maps++;return 0;}
  if(admitted>380u-q->records)admitted=380u-q->records;
  q->records+=admitted;q->strips[forced!=0]+=admitted;q->keys++;return 1;
 }
 return zoom_strips(q,id,p,forced);
}
int native_source_strips_cached(struct NativeSourceStripBudget*q,unsigned strips,int forced){
 if(!q||q->fault)return fault(q);
 if(q->records>=380){q->record_drops++;return 0;}
 if(q->keys>=210){q->key_drops++;return 0;}
 if(!strips){q->empty_maps++;return 0;}
 if(strips>380u-q->records)strips=380u-q->records;
 q->records+=strips;q->strips[forced!=0]+=strips;q->keys++;return 1;
}
int native_source_strips_free(const struct NativeSourceStripBudget*q,const struct SceneSpritePools*p,uint16_t out[2]){
 if(!q||q->fault||!p||!p->valid||!out||p->lower_end>p->upper_begin||p->upper_begin>p->forced_begin||p->forced_begin>380)return 0;
 unsigned limit[2]={p->upper_begin-p->lower_end,380-p->forced_begin};
 /*05B400 saturates independently at each range boundary. Sort direction
  * changes WHICH strips survive, but not the final number of free strips. */
 for(unsigned i=0;i<2;i++)out[i]=q->strips[i]<limit[i]?limit[i]-q->strips[i]:0;
 return 1;
}
