#include <assert.h>
#include <stdio.h>
#include "native_options.h"
#include "native_link.h"

static void send_packet(struct NativeLink *from,struct NativeLink *to){
 uint16_t packet[NLINK_WORDS];
 unsigned n=native_link_packet(from,packet);
 assert(n && native_link_receive(to,packet,n));
}
int main(void){
 struct NativeOptions o=NATIVE_OPTIONS_DEFAULT;
 assert(o.difficulty==3);
 assert(native_menu_move(0,1)==2&&native_menu_move(2,0)==0);
 assert(native_menu_move(3,1)==6&&native_menu_move(6,0)==3);
 for(unsigned i=1;i<=8;i++){
  native_option_change(&o,OPT_DIFFICULTY,1);assert(o.difficulty==(3+i)%8);
 }
 for(unsigned i=1;i<=8;i++){
  native_option_change(&o,OPT_DIFFICULTY,-1);assert(o.difficulty==(11-i)%8);
 }
 native_option_change(&o,OPT_AUTO,1);assert(o.autofire);
 native_option_change(&o,OPT_BRIGHTNESS,-1);assert(o.brightness==5);
 native_option_change(&o,OPT_BRIGHTNESS,1);assert(o.brightness==1);
 native_option_change(&o,OPT_FLASH,1);assert(o.flash==FLASH_FULL);
 native_option_change(&o,OPT_FLASH,1);assert(o.flash==FLASH_OFF);
 native_option_change(&o,OPT_FLASH,-1);assert(o.flash==FLASH_FULL);
 struct NativeLink a,b;
 struct NativeSessionConfig s={.initial_players=1,.initial_lives=3};
 struct SourceRng rng={0};
 struct NativeLinkConfig cfg;
 assert(native_link_config(&cfg,&s,&rng,7));
 assert(native_link_init(&a,0,&cfg)&&native_link_init(&b,1,&cfg));
 send_packet(&a,&b);send_packet(&b,&a);
 assert(!native_link_select_game(&b,0,7)&&!native_link_select_game(&a,0,8));
 for(unsigned i=0;i<8;i++){
  unsigned rank=7-i;
  assert(native_link_select_game(&a,i/4,rank)&&!a.agreed);
  send_packet(&a,&b);send_packet(&b,&a);
  assert(a.agreed&&b.agreed&&a.config_hash==b.config_hash);
  assert(b.config.session.difficulty==rank&&b.config.session.first_character==i/4);
 }
 assert(native_link_start(&a)&&native_link_start(&b));
 for(unsigned i=0;i<=40;i++){
  struct NativeLinkInput x={.keys=1,.checksum=0x8a000001u+i},y=x,out[2];
  y.keys=2;
  if(i==40)y.checksum++;
  assert(native_link_offer(&a,&x)&&native_link_offer(&b,&y));
  send_packet(&a,&b);send_packet(&b,&a);send_packet(&a,&b);
  if(i==40){assert(native_link_take(&a,out)==-1&&a.state==NLINK_DESYNC);break;}
  assert(native_link_take(&a,out)==1&&native_link_take(&b,out)==1);
  assert(out[0].keys==1&&out[1].keys==2);
  assert(out[0].checksum==(i%10?0:x.checksum));
 }
 assert(native_link_init(&a,0,&cfg));
 cfg.build[0]^=1;
 assert(native_link_init(&b,1,&cfg));
 uint16_t packet[NLINK_WORDS];
 unsigned n=native_link_packet(&a,packet);
 native_link_receive(&b,packet,n);assert(b.state==NLINK_MISMATCH);
 puts("Options, link frames, checksum divergence and build mismatch passed");
}
