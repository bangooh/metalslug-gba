#include <stddef.h>
#include "native_link.h"
#include "../generated/native-link-build.h"
volatile struct NativeLinkDiagnostic native_link_diagnostic;
enum {CHECKSUM_PERIOD=10};
enum {MAGIC=0x4d53,HELLO_WORDS=58,FRAME_WORDS=20,FAST_WORDS=8};
#define crc native_link_crc
uint16_t native_link_crc(const uint16_t*p,unsigned n){
 /* Same CCITT polynomial and low-byte-first wire order, one lookup per byte. */
 static const uint16_t table[256]={
  0x0000,0x1021,0x2042,0x3063,0x4084,0x50a5,0x60c6,0x70e7,
  0x8108,0x9129,0xa14a,0xb16b,0xc18c,0xd1ad,0xe1ce,0xf1ef,
  0x1231,0x0210,0x3273,0x2252,0x52b5,0x4294,0x72f7,0x62d6,
  0x9339,0x8318,0xb37b,0xa35a,0xd3bd,0xc39c,0xf3ff,0xe3de,
  0x2462,0x3443,0x0420,0x1401,0x64e6,0x74c7,0x44a4,0x5485,
  0xa56a,0xb54b,0x8528,0x9509,0xe5ee,0xf5cf,0xc5ac,0xd58d,
  0x3653,0x2672,0x1611,0x0630,0x76d7,0x66f6,0x5695,0x46b4,
  0xb75b,0xa77a,0x9719,0x8738,0xf7df,0xe7fe,0xd79d,0xc7bc,
  0x48c4,0x58e5,0x6886,0x78a7,0x0840,0x1861,0x2802,0x3823,
  0xc9cc,0xd9ed,0xe98e,0xf9af,0x8948,0x9969,0xa90a,0xb92b,
  0x5af5,0x4ad4,0x7ab7,0x6a96,0x1a71,0x0a50,0x3a33,0x2a12,
  0xdbfd,0xcbdc,0xfbbf,0xeb9e,0x9b79,0x8b58,0xbb3b,0xab1a,
  0x6ca6,0x7c87,0x4ce4,0x5cc5,0x2c22,0x3c03,0x0c60,0x1c41,
  0xedae,0xfd8f,0xcdec,0xddcd,0xad2a,0xbd0b,0x8d68,0x9d49,
  0x7e97,0x6eb6,0x5ed5,0x4ef4,0x3e13,0x2e32,0x1e51,0x0e70,
  0xff9f,0xefbe,0xdfdd,0xcffc,0xbf1b,0xaf3a,0x9f59,0x8f78,
  0x9188,0x81a9,0xb1ca,0xa1eb,0xd10c,0xc12d,0xf14e,0xe16f,
  0x1080,0x00a1,0x30c2,0x20e3,0x5004,0x4025,0x7046,0x6067,
  0x83b9,0x9398,0xa3fb,0xb3da,0xc33d,0xd31c,0xe37f,0xf35e,
  0x02b1,0x1290,0x22f3,0x32d2,0x4235,0x5214,0x6277,0x7256,
  0xb5ea,0xa5cb,0x95a8,0x8589,0xf56e,0xe54f,0xd52c,0xc50d,
  0x34e2,0x24c3,0x14a0,0x0481,0x7466,0x6447,0x5424,0x4405,
  0xa7db,0xb7fa,0x8799,0x97b8,0xe75f,0xf77e,0xc71d,0xd73c,
  0x26d3,0x36f2,0x0691,0x16b0,0x6657,0x7676,0x4615,0x5634,
  0xd94c,0xc96d,0xf90e,0xe92f,0x99c8,0x89e9,0xb98a,0xa9ab,
  0x5844,0x4865,0x7806,0x6827,0x18c0,0x08e1,0x3882,0x28a3,
  0xcb7d,0xdb5c,0xeb3f,0xfb1e,0x8bf9,0x9bd8,0xabbb,0xbb9a,
  0x4a75,0x5a54,0x6a37,0x7a16,0x0af1,0x1ad0,0x2ab3,0x3a92,
  0xfd2e,0xed0f,0xdd6c,0xcd4d,0xbdaa,0xad8b,0x9de8,0x8dc9,
  0x7c26,0x6c07,0x5c64,0x4c45,0x3ca2,0x2c83,0x1ce0,0x0cc1,
  0xef1f,0xff3e,0xcf5d,0xdf7c,0xaf9b,0xbfba,0x8fd9,0x9ff8,
  0x6e17,0x7e36,0x4e55,0x5e74,0x2e93,0x3eb2,0x0ed1,0x1ef0,
 };
 uint16_t c=65535;
 for(unsigned i=0;i<n;i++){
  unsigned w=p[i];
  c=(uint16_t)((c<<8)^table[(c>>8)^(w&255)]);
  c=(uint16_t)((c<<8)^table[(c>>8)^(w>>8)]);
 }
 return c;
}
static void put32(uint16_t*p,uint32_t n){p[0]=(uint16_t)n;p[1]=(uint16_t)(n>>16);}
static uint32_t get32(const uint16_t*p){return p[0]|((uint32_t)p[1]<<16);}
static uint32_t hash_word(uint32_t h,uint32_t n){for(unsigned i=0;i<4;i++){h^=(n>>(8*i))&255;h*=16777619u;}return h;}
static void pack_config(const struct NativeLinkConfig*c,uint16_t*p){
 for(unsigned i=0;i<4;i++)put32(p+i*2,c->build[i]);put32(p+8,c->epoch);
 for(unsigned i=0;i<32;i++)p[10+i]=c->rng.words[i];p[42]=c->rng.head;
 const struct NativeSessionConfig*s=&c->session;
 p[43]=s->initial_players|s->initial_credits<<8;p[44]=s->free_play|s->allow_continue<<8;
 p[45]=s->initial_lives|s->time_setting<<8;p[46]=s->timing_variant<<8; /* Low byte reserved; no regional setting. */
 p[47]=s->difficulty|s->control_layout<<8;p[48]=s->blood_enabled|s->arcade_mode<<8;p[49]=s->hud_options|s->first_character<<8;
}
static void unpack_config(struct NativeLinkConfig*c,const uint16_t*p){
 for(unsigned i=0;i<4;i++)c->build[i]=get32(p+2*i);c->epoch=get32(p+8);
 for(unsigned i=0;i<32;i++)c->rng.words[i]=p[10+i];c->rng.head=p[42];
 c->session=(struct NativeSessionConfig){p[43]&255,p[43]>>8,p[44]&255,p[44]>>8,p[45]&255,p[45]>>8,0,p[46]>>8,p[47]&255,p[47]>>8,p[48]&255,p[48]>>8,(uint8_t)p[49],p[49]>>8};
}
static uint32_t config_hash(const struct NativeLinkConfig*c){uint16_t p[50];pack_config(c,p);uint32_t h=2166136261u;for(unsigned i=0;i<50;i++)h=hash_word(h,p[i]);return h;}
static int valid_config(const struct NativeLinkConfig*c){
 return c&&c->rng.head<64&&!(c->rng.head&1)&&c->session.initial_players&&c->session.initial_players<=3&&c->session.initial_credits<=99&&
  c->session.free_play<=1&&c->session.allow_continue<=1&&c->session.difficulty<8&&c->session.initial_lives&&
  c->session.time_setting<=3&&c->session.control_layout<=5&&
  c->session.blood_enabled<=1&&c->session.arcade_mode<=1&&c->session.first_character<=1;
}
int native_link_init(struct NativeLink*l,unsigned slot,const struct NativeLinkConfig*c){
 if(!l||slot>1||!valid_config(c))return 0;*l=(struct NativeLink){.config=*c,.slot=slot,.config_hash=config_hash(c)};return 1;
}
int native_link_config(struct NativeLinkConfig*c,const struct NativeSessionConfig*s,const struct SourceRng*r,uint32_t epoch){
 if(!c||!s||!r)return 0;*c=(struct NativeLinkConfig){.session=*s,.rng=*r,.epoch=epoch};
 const uint32_t build[4]=NATIVE_LINK_BUILD;for(unsigned i=0;i<4;i++)c->build[i]=build[i];return valid_config(c);
}
int native_link_select_game(struct NativeLink*l,unsigned character,unsigned difficulty){
 if(!l||l->slot||l->state>NLINK_READY||l->control!=NLCTRL_IDLE||character>1||difficulty>7)return 0;
 if(l->config.session.first_character==character&&l->config.session.difficulty==difficulty)return 1;
 l->config.session.difficulty=(uint8_t)difficulty;
 l->config.session.first_character=(uint8_t)character;
 l->config_hash=config_hash(&l->config);
 /* The guest must acknowledge the new choice before the start barrier. */
 l->agreed=0;l->state=NLINK_HELLO;l->age=0;return 1;
}
int native_link_start(struct NativeLink*l){if(!l||l->state!=NLINK_READY||!l->agreed)return 0;l->age=0;l->state=NLINK_RUNNING;return 1;}
void native_link_leave(struct NativeLink*l){if(l&&l->state<=NLINK_RUNNING)l->leave=1;}
void native_link_vblank(struct NativeLink*l){
 if(!l||l->state>NLINK_RUNNING)return;if(++l->age>=(l->state==NLINK_RUNNING?NLINK_PLAY_TIMEOUT:NLINK_TIMEOUT))l->state=NLINK_LOST;
}
unsigned native_link_packet(const struct NativeLink*l,uint16_t p[NLINK_WORDS]){
 if(!l||!p)return 0;unsigned n=l->state==NLINK_HELLO||l->state==NLINK_READY?HELLO_WORDS:FRAME_WORDS;
 /* The peers have exchanged full build/config records by JOIN.
  * Keep epoch, configuration hash and CRC on every control transition. */
 if(l->state==NLINK_READY&&l->agreed&&!l->leave&&l->control>=NLCTRL_JOIN){
  p[0]=MAGIC;p[1]=8;p[2]=NLINK_SYNC_TAG|(l->slot<<7)|(l->control<<4);
  put32(p+3,l->config.epoch);put32(p+5,l->config_hash);p[7]=crc(p,7);return 8;
 }
 if(n==FRAME_WORDS&&l->frame){
  n=(l->frame%CHECKSUM_PERIOD)?6:FAST_WORDS;p[0]=MAGIC;p[1]=n;
  p[2]=NLINK_PROTOCOL|l->slot<<4|(l->leave||l->state>NLINK_RUNNING)<<5|l->prepared<<6|l->received_valid<<7|(l->frame&15)<<8|(l->received_frame&15)<<12;
  p[3]=l->local.keys;p[4]=l->local.credits|l->local.audio_reply<<8;if(n==FAST_WORDS)put32(p+5,l->local.checksum);p[n-1]=crc(p,n-1);return n;
 }
 for(unsigned i=0;i<n;i++)p[i]=0;p[0]=MAGIC;p[1]=(uint16_t)n;p[2]=NLINK_PROTOCOL;p[3]=(uint16_t)(l->slot|(l->leave?2:0));
 if(n==HELLO_WORDS){pack_config(&l->config,p+4);put32(p+54,l->config_hash);p[56]=l->agreed|(l->control<<1);}
 else{
  put32(p+4,l->config.epoch);put32(p+6,l->config_hash);put32(p+8,l->frame);put32(p+10,l->received_frame);
  p[12]=l->prepared|(l->received_valid?2:0);p[13]=l->local.keys;p[14]=l->local.credits|l->local.audio_reply<<8;
  put32(p+15,l->local.checksum);p[17]=l->state;
 }
 p[n-1]=crc(p,n-1);return n;
}
static int mismatch(struct NativeLink*l,unsigned state){l->state=(uint8_t)state;return 0;}
static int reject(struct NativeLink*l,unsigned code,uint32_t expected,uint32_t actual){native_link_diagnostic.code=code;native_link_diagnostic.expected=expected;native_link_diagnostic.actual=actual;return mismatch(l,NLINK_MISMATCH);}
int native_link_receive(struct NativeLink*l,const uint16_t*p,unsigned n){
 if(!l||!p||l->state>NLINK_RUNNING)return 0;
 native_link_diagnostic.local_slot=l->slot;native_link_diagnostic.words=n;
 /* The guest's first stream ACK proves it has installed its receiver. */
 if(n==11&&p[0]==MAGIC&&p[1]==n&&p[2]==NLINK_BULK_ACK){
  if(!l->slot&&l->control==NLCTRL_STREAM&&get32(p+3)==l->config.epoch&&crc(p,n-1)==p[n-1]){l->peer_control=NLCTRL_STREAM;l->age=0;}return 1;
 }
 if(n==8&&(p[2]&0xff0f)==NLINK_SYNC_TAG){
  unsigned op=(p[2]>>4)&7;
  if(l->state!=NLINK_READY||!l->agreed||p[0]!=MAGIC||p[1]!=8||
     ((p[2]>>7)&1)==l->slot||op<NLCTRL_JOIN||op>NLCTRL_DONE||
     get32(p+3)!=l->config.epoch||get32(p+5)!=l->config_hash||crc(p,7)!=p[7])return 1;
  l->peer_control=op;l->age=0;return 1;
 }
 uint32_t number,ack,checksum;unsigned flags,keys,extra;
 if(n==FAST_WORDS||n==6){
  if(p[0]!=MAGIC||p[1]!=n||crc(p,n-1)!=p[n-1]){l->bad_packets++;return 1;}
  /* Frame zero uses the full epoch/config packet, so compact packets can
   * only follow a completed, fingerprint-checked handshake and barrier. */
  if(!l->agreed||l->state!=NLINK_RUNNING)return 1;
  if((p[2]&15)!=NLINK_PROTOCOL)return reject(l,1,NLINK_PROTOCOL,p[2]&15);
  /* Decode straight into the common barrier fields. Compact packets
   * have no epoch/config fields and were already CRC checked above. */
  number=l->frame+((((p[2]>>8)-l->frame+8)&15)-8);
  ack=l->frame+((((p[2]>>12)-l->frame+8)&15)-8);
  unsigned expected=(number%CHECKSUM_PERIOD)?6:FAST_WORDS;
  if(n!=expected)return reject(l,6,expected,n);
  unsigned slot=(p[2]>>4)&1;native_link_diagnostic.peer_slot=slot;
  if(slot==l->slot)return reject(l,2,l->slot^1,slot);
  if(p[2]&32)return mismatch(l,NLINK_LEFT);
  l->peer_running=1;
  flags=(p[2]>>6)&3;keys=p[3];extra=p[4];checksum=n==FAST_WORDS?get32(p+5):0;
  goto frame_barrier;
 }
 if((n!=HELLO_WORDS&&n!=FRAME_WORDS)||p[0]!=MAGIC||p[1]!=n||crc(p,n-1)!=p[n-1]){l->bad_packets++;return 1;}
 native_link_diagnostic.peer_slot=p[3]&1;
 if(p[2]!=NLINK_PROTOCOL)return reject(l,1,NLINK_PROTOCOL,p[2]);
 if((p[3]&1)==l->slot)return reject(l,2,l->slot^1,p[3]&1);
 if(n==HELLO_WORDS){
  struct NativeLinkConfig peer;unpack_config(&peer,p+4);
  for(unsigned i=0;i<4;i++)if(peer.build[i]!=l->config.build[i])return reject(l,3,l->config.build[i],peer.build[i]);
  if(!valid_config(&peer)||config_hash(&peer)!=get32(p+54)){l->bad_packets++;return 1;}
  if(p[3]&2)return mismatch(l,NLINK_LEFT);
  if(l->state==NLINK_RUNNING){if(peer.epoch!=l->config.epoch)return reject(l,4,l->config.epoch,peer.epoch);return 1;}
  int changed=!l->agreed;
  if(l->slot){l->config=peer;l->config_hash=get32(p+54);l->agreed=1;l->state=NLINK_READY;}
  else if(get32(p+54)==l->config_hash&&(p[56]&1)){l->agreed=1;l->state=NLINK_READY;}
  l->peer_control=(uint8_t)(p[56]>>1);
  if((changed&&l->agreed)||l->state==NLINK_READY)l->age=0;return 1;
 }
 if(get32(p+4)!=l->config.epoch)return reject(l,4,l->config.epoch,get32(p+4));
 if(get32(p+6)!=l->config_hash)return reject(l,5,l->config_hash,get32(p+6));
 if(l->state==NLINK_HELLO&&!l->slot){l->agreed=1;l->state=NLINK_READY;}
 if(p[3]&2||p[17]>NLINK_RUNNING)return mismatch(l,NLINK_LEFT);
 if(p[17]==NLINK_RUNNING)l->peer_running=1;
 number=get32(p+8);ack=get32(p+10);flags=p[12];keys=p[13];extra=p[14];checksum=get32(p+15);
frame_barrier:;
 int32_t delta=(int32_t)(number-l->frame);
 if(delta>1||delta< -1){l->bad_packets++;return 1;}
 int progressed=0;
 if(flags&2){
  if((int32_t)(ack-l->frame)>0)return mismatch(l,NLINK_DESYNC);
  if(!l->ack_valid||(int32_t)(ack-l->peer_ack)>0){l->peer_ack=ack;l->ack_valid=1;progressed=1;}
 }
 if((flags&1)&&delta>=0){
  if(keys&~1023u)return mismatch(l,NLINK_FAULT);
  struct NativeLinkPeerFrame*f=&l->peer[number&1];struct NativeLinkInput in={keys,extra&255,extra>>8,checksum};
  if(f->valid&&f->number==number&&(f->input.keys!=in.keys||f->input.credits!=in.credits||f->input.audio_reply!=in.audio_reply||f->input.checksum!=in.checksum))return mismatch(l,NLINK_DESYNC);
  if(!f->valid||f->number!=number)progressed=1;
  *f=(struct NativeLinkPeerFrame){.input=in,.number=number,.valid=1};
  if(!l->received_valid||(int32_t)(number-l->received_frame)>=0){l->received_frame=number;l->received_valid=1;}
 }
 if(progressed)l->age=0;return 1;
}
int native_link_offer(struct NativeLink*l,const struct NativeLinkInput*in){
 if(!l||!in||l->state!=NLINK_RUNNING||in->keys&~1023u)return 0;
 if(l->prepared)return 1;l->local=*in;
 /* Compact frames omit the checksum. Normalize both peers identically. */
 if(l->frame%CHECKSUM_PERIOD)l->local.checksum=0;
 l->prepared=1;return 1;
}
int native_link_take(struct NativeLink*l,struct NativeLinkInput out[2]){
 if(!l||!out||l->state!=NLINK_RUNNING||l->leave)return -1;
 struct NativeLinkPeerFrame*f=&l->peer[l->frame&1];
 if(!l->prepared||!f->valid||f->number!=l->frame||!l->ack_valid||l->peer_ack!=l->frame)return 0;
 if(l->local.checksum!=f->input.checksum){l->state=NLINK_DESYNC;return -1;}
 out[l->slot]=l->local;out[l->slot^1]=f->input;f->valid=0;l->prepared=0;l->frame++;return 1;
}
/* Collision is word-aligned. Keep the byte order and the full checksum
 * interval unchanged, but fetch four bytes per EWRAM read. */
#if defined(__arm__) && defined(__ARMEL__)
/* Keep the periodic collision-map scan in single-cycle code memory.
 * ARM7TDMI has no barrel-shifted byte load. Read a complete aligned
 * word and use the same four byte updates as the portable code. */
__attribute__((target("arm"),noinline,long_call,section(".collision_scan")))
static uint32_t collision_hash(uint32_t h,const struct SceneMaps*m){
 _Static_assert(offsetof(struct SceneMaps,collision)%4==0 && sizeof(m->collision)%4==0,"collision alignment");
 typedef uint32_t AliasWord __attribute__((may_alias));
 const AliasWord *words=(const AliasWord*)(const void*)m->collision;
 /* Prevent GCC from expanding the constant multiplication to five
  * instructions, without changing the value or the order of updates. */
 uint32_t prime=16777619u;
 __asm__("" : "+r"(prime));
 for(unsigned i=0;i<sizeof(m->collision)/4;i++){
  uint32_t w=words[i];
  h=(h^(w&255))*prime;
  h=(h^((w>>8)&255))*prime;
  h=(h^((w>>16)&255))*prime;
  h=(h^(w>>24))*prime;
 }
 return h;
}
#endif
uint32_t native_link_world_checksum(const struct NativePlayWorld*w){
 /* Semantic state only: no C padding, stack bytes or native pointers. This
  * is a divergence guard, not a proof that every private actor field agrees. */
 if(!w)return 0;uint32_t h=2166136261u;h=hash_word(h,w->ticks);h=hash_word(h,w->rng.head);
 for(unsigned i=0;i<32;i++)h=hash_word(h,w->rng.words[i]);
 h=hash_word(h,w->entities.active_count);h=hash_word(h,w->enemies.mission_time);
 if(w->session){const struct NativeSession*s=w->session;h=hash_word(h,s->state|s->credits<<8|s->paused<<16|(uint32_t)s->transition_hold<<24);
  for(unsigned i=0;i<2;i++)h=hash_word(h,s->player[i].state|s->player[i].lives<<8|s->auto_fire[i].enabled<<16|s->auto_fire[i].l_held<<24|(uint32_t)s->auto_fire[i].phase<<25);}
 if(w->scene_runtime){const struct SceneRuntime*s=w->scene_runtime;h=hash_word(h,s->camera.x);h=hash_word(h,s->camera.y);h=hash_word(h,s->command|s->scene<<16);
#if defined(__arm__) && defined(__ARMEL__)
  h=collision_hash(h,&s->maps);
#else
  for(unsigned i=0;i<sizeof(s->maps.collision);i++){h^=s->maps.collision[i];h*=16777619u;}
#endif
 }
 for(unsigned i=1;i<ENTITY_CAPACITY;i++){
  const struct NativeEntity*e=&w->entities.nodes[i];if(!e->active)continue;h=hash_word(h,i|e->generation<<16);h=hash_word(h,e->kind|e->deleting<<8);
  const struct PlayerTransform*t=0;const struct Animation*a=0;
  if(e->kind==ENTITY_PLAYER||e->kind==ENTITY_PLAYER_ARM){const struct PlayerActionLayer*p=e->kind==ENTITY_PLAYER?&e->payload.player.actor:&e->payload.arm;t=&p->transform;a=&p->animation;h=hash_word(h,(uint16_t)p->hit.hp);}
  else {const struct WeaponActor*p=entity_weapon_actor((struct NativeEntity*)e);if(p){t=&p->transform;a=&p->animation;h=hash_word(h,(uint16_t)p->hit.hp|p->state<<16);}}
  if(t){h=hash_word(h,(uint32_t)t->x);h=hash_word(h,(uint32_t)t->y);h=hash_word(h,t->facing|t->priority<<8);}
  if(a)h=hash_word(h,a->cursor|a->delay<<16|(uint32_t)a->freeze<<24);
 }
 return h;
}

uint32_t native_link_frame_checksum(const struct NativeLink*l,const struct NativePlayWorld*w){return l->frame%CHECKSUM_PERIOD?0:native_link_world_checksum(w);}
