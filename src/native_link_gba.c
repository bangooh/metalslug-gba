#include "native_link.h"
#include "gba_interrupts.h"
#define R16(a) (*(volatile uint16_t*)(uintptr_t)(a))
enum {MAGIC=0x4d53,PACE_TICKS=128,LOBBY_TICKS=512}; /* Longer HELLO verification needs a wider service interval. */
static void (*bulk_receive)(void*,const uint16_t*,unsigned);
static void*bulk_context;
static struct NativeLink* volatile connection;
static uint16_t transmit[2][NLINK_WIRE_WORDS],receive[1][NLINK_WIRE_WORDS];
static uint8_t lengths[2];
static volatile uint32_t wire_errors;
static volatile uint8_t active,pending,pending_valid;
static volatile uint8_t leave_sent;
/* Use the final spare EWRAM area, past the fixed QA addresses. Only the
 * serial ISR advances this counter, after completion of the last word. */
static uint8_t wire_ack __attribute__((section(".obj_visibility")));
static uint8_t position,in_position,in_length,slot;
static uint8_t role_ready,ready_samples,ready_si;
static uint16_t ready_line;
#include "radio_packet.h"
extern int radio_open(unsigned),radio_ready(void),radio_exchange(const uint16_t*,unsigned,uint16_t*);
extern void radio_stop(void);
static struct RadioRx radio_rx;
static unsigned wireless,part,last_line;
int native_link_radio_active(void){return wireless;}
static void transfer_irq(void*ctx){
 (void)ctx;R16(0x04000202)=32;
 if(!connection||!role_ready||slot||connection->state>NLINK_RUNNING)return;
 /* Once the host has consumed its pair, repeating idle words at full
  * speed burns IRQ time throughout simulation. Keep clocking ACKs, then
  * resume normal pacing when a new input is published. */
 unsigned pace=(bulk_receive||connection->control>=NLCTRL_JOIN)?PACE_TICKS:LOBBY_TICKS;
 if(connection->state==NLINK_RUNNING&&!bulk_receive)
 {
  struct NativeLink*l=connection;
  /* Local receipt does not mean the peer received our ACK. Clock its
   * first complete copy at normal speed, even across native_link_take.
   * Only slow redundant words. On a wire error repeat at normal pace. */
  if(l->leave||(l->received_valid&&wire_ack!=(16|(l->received_frame&15))))
   pace=PACE_TICKS;
  else if(!l->prepared)pace=2304;
  else if(!pending_valid&&l->ack_valid&&l->peer_ack==l->frame&&
          l->received_valid&&l->received_frame==l->frame)pace=1536;
  else pace=PACE_TICKS;
 }
 R16(0x04000108)=65536-pace;
 uint16_t status=R16(0x04000128);
 if(!(R16(0x04000202)&128)&&!(status&128)&&(status&8))R16(0x04000128)=0x6083;
}
/* Only serialized state invalidates the published packet. Recomputing CRC
 * on every idle poll used to delay starting the next individual SIO word. */
static struct {uint32_t config,frame,received;unsigned flags;} published;
static uint8_t published_valid;

static void serial_irq(void*ctx){(void)ctx;native_link_gba_irq();}
static void publish_locked(int foreground){
 if(bulk_receive)return;
 struct NativeLink*l=connection;
 unsigned flags=l->state|l->prepared<<8|l->received_valid<<9|l->leave<<10|l->agreed<<11|l->control<<16;
 if(published_valid&&published.config==l->config_hash&&published.frame==l->frame&&published.received==l->received_frame&&published.flags==flags)return;
 uint16_t packet[NLINK_WORDS];unsigned count=native_link_packet(l,packet);if(!count)return;
 published.config=l->config_hash;published.frame=l->frame;published.received=l->received_frame;published.flags=flags;published_valid=1;
 unsigned next=active^1;
 for(unsigned i=0;i<count;i++)transmit[next][i]=packet[i];lengths[next]=(uint8_t)count;pending=(uint8_t)next;
 __asm__ volatile("":::"memory");pending_valid=1;
 /* A ready master owns the serial clock. At a clean boundary the
  * first word has not been transferred yet. Replace the staged copy
  * without completing a whole redundant packet. Never do this on the
  * slave, during BUSY, or with an unhandled serial/timer interrupt. */
 if(foreground&&!slot&&role_ready&&l->state==NLINK_RUNNING&&l->frame&&l->prepared){
  if(!position&&!(R16(0x04000128)&128)&&!(R16(0x04000202)&160)){
   active=next;pending_valid=0;R16(0x0400012a)=transmit[next][0];
  }
  /* Restart Timer 2 even when a word must be preserved. Otherwise
   * the first new input after a BUSY interval can wait for the
   * entire idle reload. transfer_irq still gates every SIO start
   * on BUSY and the pending serial interrupt. */
  R16(0x0400010a)=0;R16(0x04000108)=65536-PACE_TICKS;R16(0x0400010a)=0xc1;
 }
}
static void publish(void){uint16_t ime=R16(0x04000208);R16(0x04000208)=0;__asm__ volatile("":::"memory");publish_locked(1);__asm__ volatile("":::"memory");R16(0x04000208)=ime;}
void native_link_gba_stop(void){
 if(wireless){radio_stop();wireless=0;}
 uint16_t ime=R16(0x04000208);R16(0x04000208)=0;
 R16(0x04000200)&=(uint16_t)~160;R16(0x04000128)=0;R16(0x0400010a)=0;R16(0x04000202)=128;
 connection=0;bulk_receive=0;bulk_context=0;role_ready=ready_samples=0;native_irq_set(7,0,0);native_irq_set(5,0,0);R16(0x04000208)=ime;
}
/* An open port may read READY with SI high. Protect a master, a
 * pending IRQ, and a slave already receiving the cable handshake. */
int native_link_gba_release_idle(void){
 uint16_t ime=R16(0x04000208);R16(0x04000208)=0;
 struct NativeLink*l=connection;
 unsigned port=R16(0x04000128);
 int idle=l&&!wireless&&!bulk_receive&&!l->agreed&&l->state==NLINK_HELLO&&
  !(port&128)&&(port&12)!=8&&!(R16(0x04000202)&128)&&!in_position&&
  native_link_diagnostic.peer_slot==255;
 if(idle)native_link_gba_stop();
 R16(0x04000208)=ime;return idle;
}
int native_link_gba_init(struct NativeLink*l,const struct NativeLinkConfig*c){
 if(!l||!c)return 0;uint16_t ime=R16(0x04000208);R16(0x04000208)=0;native_link_gba_stop();
 native_link_diagnostic=(struct NativeLinkDiagnostic){0};
 R16(0x04000134)=0;R16(0x04000128)=0x6003;native_link_diagnostic.sio_initial=R16(0x04000128);slot=0;role_ready=ready_samples=0;ready_line=65535;native_link_diagnostic.local_slot=255;native_link_diagnostic.peer_slot=255;
 if(!native_link_init(l,slot,c)){R16(0x04000208)=ime;return 0;}connection=l;
 active=pending=pending_valid=position=in_position=in_length=leave_sent=0;wire_errors=0;wire_ack=0;
 published_valid=0;
 lengths[0]=(uint8_t)native_link_packet(l,transmit[0]);R16(0x0400012a)=transmit[0][0];
 R16(0x04000108)=65536-LOBBY_TICKS;native_irq_set(5,transfer_irq,0);R16(0x04000202)=32;
 /* L2: no clock start until all units are ready and SI is stable. */
 native_irq_set(7,serial_irq,0);R16(0x04000202)=128;R16(0x04000200)|=128;R16(0x04000208)=ime;return 1;
}
#if defined(__arm__)
__attribute__((target("arm")))
#endif
void native_link_gba_irq(void){
 if(!(R16(0x04000202)&128))return;
 struct NativeLink*l=connection;if(!l){R16(0x04000202)=128;return;}
 /* Diablo coop_wire receive_sample: BUSY makes ERROR undefined. Snapshot
  * all completed registers together before interpreting status or data.
  * In an IRQ, discard a stale notification while BUSY; its new completion
  * will raise IF again. Framed retransmission resynchronizes at MAGIC. */
 uint16_t status=R16(0x04000128);
 if(status&128){R16(0x04000202)=128;in_position=0;return;}
 native_link_diagnostic.sio_last=status;
 uint16_t value=R16(slot?0x04000120:0x04000122);
 uint16_t third=R16(0x04000124),fourth=R16(0x04000126),after=R16(0x04000128);
 R16(0x04000202)=128;
 if((after&128)||((status^after)&0x70)){in_position=0;return;}
 if(!role_ready){R16(0x0400012a)=MAGIC;return;}
 unsigned actual_id=(status>>4)&3;
 if(!(status&64)&&actual_id<2&&actual_id!=slot&&!l->agreed&&l->state==NLINK_HELLO){
  slot=(uint8_t)actual_id;l->slot=slot;native_link_diagnostic.local_slot=slot;
  position=in_position=in_length=active=pending=pending_valid=0;published_valid=0;
  lengths[0]=(uint8_t)native_link_packet(l,transmit[0]);
  if(slot){R16(0x0400010a)=0;R16(0x04000200)&=(uint16_t)~32;}
  else{R16(0x04000200)|=32;R16(0x0400010a)=0xc1;}
  R16(0x0400012a)=transmit[0][0];return;
 }
 if((status&64)||actual_id!=slot||third!=65535||fourth!=65535){
  /* Failed wire words do not advance the peer packet parser. Resync at the
   * next magic word; absence of complete packets eventually times out. */
  in_position=0;wire_errors++;wire_ack=0;
 }else{
  unsigned row=0;
  if(!in_position){if(value==MAGIC){receive[row][0]=value;in_position=1;}}
  else{
   int valid=1;
   if(in_position==1){if(value<4||value>(bulk_receive?NLINK_WIRE_WORDS:NLINK_WORDS)){in_position=0;valid=0;}else in_length=(uint8_t)value;}
   if(valid)receive[row][in_position++]=value;
   if(valid&&in_position==in_length){
    /* Validate and acknowledge complete input while the main thread renders.
     * Main input offer/take hold IME while updating the shared link state. */
    if(bulk_receive)bulk_receive(bulk_context,receive[row],in_length);
    else native_link_receive(l,receive[row],in_length);
    publish_locked(0);in_position=0;
   }
  }
 }
 if(++position>=lengths[active]){
  if(!bulk_receive&&l->state==NLINK_RUNNING&&!(status&64)&&actual_id==slot&&
     third==65535&&fourth==65535&&(lengths[active]==6||lengths[active]==8)&&
     (transmit[active][2]&128))wire_ack=(uint8_t)(16|(transmit[active][2]>>12));
  if(!bulk_receive&&((lengths[active]==8||lengths[active]==6)?(transmit[active][2]&32):(transmit[active][3]&2)))leave_sent=1;
  position=0;
  if(pending_valid){active=pending;pending_valid=0;}
  else if(bulk_receive&&!slot&&transmit[active][2]==NLINK_BULK_DATA){
   /* Wait for ACK using a short idle frame. Repeating a full64-word block
    * otherwise delays every next block by another entire wire packet. */
   transmit[active][0]=MAGIC;transmit[active][1]=lengths[active]=4;transmit[active][2]=0x5350;
   transmit[active][3]=native_link_crc(transmit[active],3);
  }
 }
 R16(0x0400012a)=transmit[active][position];
}
int native_link_gba_leave_complete(void){return leave_sent;}
void native_link_gba_send(const uint16_t*p,unsigned n){
 if(!p||n<4||n>(wireless?40:NLINK_WIRE_WORDS))return;
 if(wireless){
  for(unsigned i=0;i<n;i++)transmit[1][i]=p[i];
  lengths[1]=n;return;
 }
 uint16_t ime=R16(0x04000208);R16(0x04000208)=0;
 unsigned next=active^1;for(unsigned i=0;i<n;i++)transmit[next][i]=p[i];lengths[next]=(uint8_t)n;
 pending=(uint8_t)next;__asm__ volatile("":::"memory");pending_valid=1;R16(0x04000208)=ime;
}
void native_link_gba_bulk(void (*receive_hook)(void*,const uint16_t*,unsigned),void*ctx){
 uint16_t ime=R16(0x04000208);R16(0x04000208)=0;
 bulk_context=ctx;bulk_receive=receive_hook;
 if(wireless){published_valid=0;part=0;radio_rx.mask=0;lengths[1]=0;}
 else if(!receive_hook){published_valid=0;publish_locked(1);}
 R16(0x04000208)=ime;
}
int native_link_radio_init(struct NativeLink*l,const struct NativeLinkConfig*c,unsigned join){
 native_link_gba_stop();
 if(!native_link_init(l,join,c))return 0;
 native_link_diagnostic=(struct NativeLinkDiagnostic){.local_slot=join,.peer_slot=255};
 if(!radio_open(join)){radio_stop();return 0;}
 published_valid=0;connection=l;slot=join;role_ready=leave_sent=part=0;radio_rx=(struct RadioRx){0};
 last_line=R16(0x04000006);wireless=1;return 1;
}
static int radio_poll(struct NativeLink*l){
 if(l->state>NLINK_RUNNING)return 0;
 unsigned line=R16(0x04000006);
 unsigned elapsed=line>=last_line?line-last_line:line+228-last_line;
 /* Most foreground polls are earlier than any possible deadline. */
 if(elapsed<20u)return 1;
 /* Only accelerate exchanges while waiting for this input pair. */
 unsigned waiting=role_ready&&l->state==NLINK_RUNNING&&l->prepared&&
  (!l->received_valid||l->received_frame!=l->frame||!l->ack_valid||l->peer_ack!=l->frame);
 if(elapsed<(bulk_receive?20u:waiting?20u:role_ready?36u:170u))return 1;
 last_line=line;
 if(!role_ready){
  int ready=radio_ready();
  if(ready<0)goto lost;
  if(!ready){l->age=0;return 1;}
  role_ready=1;native_link_diagnostic.peer_slot=slot^1;
 }
 unsigned did_reply=0;
exchange_next:;
 uint16_t tx[40],rx[40];
 const uint16_t*p=transmit[bulk_receive!=0];
 unsigned n;
 if(bulk_receive)n=lengths[1];
 else if(l->state==NLINK_RUNNING&&l->frame){
  /* Prepared input is immutable for this frame. Reuse only the serialized
   * packet, still exchange and validate every incoming response. */
  unsigned flags=l->prepared|(l->received_valid<<1)|(l->leave<<2)|(l->slot<<3);
  if(!published_valid||published.frame!=l->frame||
     published.received!=l->received_frame||published.flags!=flags){
   lengths[0]=native_link_packet(l,transmit[0]);
   published.frame=l->frame;published.received=l->received_frame;
   published.flags=flags;published_valid=1;
  }
  n=lengths[0];
 }else{published_valid=0;n=native_link_packet(l,transmit[0]);}
 if(!n)goto lost;
 unsigned len=radio_encode(p,n,&part,tx);
 int got=radio_exchange(tx,len,rx);
 /* A transient command failure must not end an established session.
  * Only fresh peer progress resets the shared cable/RFU deadline. */
 if(got<0){if(l->state==NLINK_RUNNING)return 1;goto lost;}
 if(l->leave&&!part)leave_sent=1;
 if(got){
  unsigned words=radio_decode(&radio_rx,rx,got,l->config.epoch,receive[0]);
  if(words&&bulk_receive){bulk_receive(bulk_context,receive[0],words);return 1;}
  if(words&&receive[0][2]==NLINK_BULK_DATA)return 1;
  if(words){
   if(!native_link_receive(l,receive[0],words))return 0;
   /* A reply to our own offer can also carry the missing peer input.
    * Give the peer its first ACK before our early simulation starts.
    * Accept the return packet as usual. Never chain further retries. */
   if(!did_reply&&!bulk_receive&&l->state==NLINK_RUNNING&&l->frame&&
      l->prepared&&!l->leave&&l->ack_valid&&l->peer_ack==l->frame&&
      l->received_valid&&l->received_frame==l->frame&&
      published_valid&&published.frame==l->frame&&
      (published.received!=l->frame||!(published.flags&2))){
    did_reply=1;last_line=R16(0x04000006);goto exchange_next;
   }
  }
 }
 return 1;
lost:
 l->state=NLINK_LOST;return 0;
}
int native_link_gba_poll(void){
 if(wireless)return radio_poll(connection);
 struct NativeLink*l=connection;if(!l)return 0;
 /* Only receive IRQs mutate the ACK and they republish it in place.
  * A prepared local input stays immutable until native_link_take. */
 if(l->state==NLINK_RUNNING&&l->prepared&&!l->leave&&!wire_errors&&
    published_valid&&published.frame==l->frame&&(published.flags&256))return 1;
 uint16_t ime=R16(0x04000208);R16(0x04000208)=0;
 if(role_ready&&!l->agreed&&l->state==NLINK_HELLO){
  uint16_t status=R16(0x04000128);
  /* An idle listener may have chosen a provisional slave role before a
   * cable was inserted. Re-evaluate it without waiting15s for timeout. */
  if(!(status&128)&&(!(status&8)||((status>>2)&1)!=slot)){
   role_ready=ready_samples=0;ready_line=65535;native_link_diagnostic.local_slot=255;
   R16(0x0400010a)=0;R16(0x04000200)&=(uint16_t)~32;
  }
 }
 if(!role_ready){
  uint16_t status=R16(0x04000128),line=R16(0x04000006);native_link_diagnostic.sio_last=status;
  if((status&0x88)!=8){ready_samples=0;ready_line=65535;}
  else if(line!=ready_line){
   uint8_t si=(status&4)?1:0;ready_line=line;
   if(!ready_samples||si!=ready_si){ready_si=si;ready_samples=1;}else if(ready_samples<8)ready_samples++;
   if(ready_samples>=8){
    slot=ready_si;l->slot=slot;native_link_diagnostic.local_slot=slot;
    active=pending=pending_valid=position=in_position=in_length=0;published_valid=0;
    lengths[0]=(uint8_t)native_link_packet(l,transmit[0]);R16(0x0400012a)=transmit[0][0];role_ready=1;
    if(!slot){R16(0x04000202)=32;R16(0x04000200)|=32;R16(0x04000108)=65536-LOBBY_TICKS;R16(0x0400010a)=0xc1;}
   }
  }
  if(!role_ready){R16(0x04000208)=ime;return l->state<=NLINK_RUNNING;}
 }
 l->bad_packets+=wire_errors;wire_errors=0;R16(0x04000208)=ime;
 publish();
 if(l->state>NLINK_RUNNING)return 0;

 return 1;
}

/* Foreground only. Exchange the next input between rendering passes. */
void native_link_render_poll(void){
 struct NativeLink*l=connection;
 if(!wireless||!l||l->state!=NLINK_RUNNING||!l->prepared)return;
 if(l->ack_valid&&l->peer_ack==l->frame&&l->received_valid&&
    l->received_frame==l->frame&&published_valid&&published.frame==l->frame&&
    published.received==l->frame&&(published.flags&3)==3)return;
 radio_poll(l);
}
/* Final foreground opportunity before the resident tile pass. */
void native_link_render_pending(void){
 struct NativeLink*l=connection;
 if(wireless&&l&&l->state==NLINK_RUNNING&&l->prepared&&
    (!l->ack_valid||l->peer_ack!=l->frame||!l->received_valid||l->received_frame!=l->frame))
  radio_poll(l);
}
