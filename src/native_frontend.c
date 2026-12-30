#include "native_frontend.h"
#include "native_options.h"
struct NativeOptions native_options=NATIVE_OPTIONS_DEFAULT;
#include "native_inflate.h"
#include "../m1_native/runtime.h"
#include "native_link.h"
#include "../generated/result-data.h"
extern const uint8_t title_tiles[],hud_font[];
extern const uint8_t title_maps[];
extern const uint16_t title_palette[];
#define R16(a) (*(volatile uint16_t*)(a))
static void copy(const void*s,uintptr_t dest,unsigned bytes){
 volatile uint32_t*d=(volatile uint32_t*)0x040000d4;d[2]=0;d[0]=(uintptr_t)s;d[1]=dest;
 __asm__ volatile("":::"memory");d[2]=0x84000000u|(bytes/4);while(d[2]&0x80000000u){}
}
static void text(unsigned x,unsigned y,const char*s){
 volatile uint16_t*m=(volatile uint16_t*)0x0600f800;
 for(;*s&&x<30;s++,x++)m[y*32+x]=0xf000+(uint8_t)*s;
}
static void number(unsigned x,unsigned y,unsigned n,unsigned digits,int hex){
 char s[9];if(digits>8)return;s[digits]=0;
 for(unsigned i=digits;i;i--){unsigned v=hex?n&15:n%10;n=hex?n>>4:n/10;s[i-1]="0123456789ABCDEF"[v];}text(x,y,s);
}
static char glyph(unsigned value){
 static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890.?!- ";
 for(unsigned i=0;i<40;i++)if(result_alphabet[i]==value)return alphabet[i];return ' ';
}
/* Small version label for the title's lower-left corner: a 3x5 pixel face
 * (narrower than the 8x8 HUD font), drawn into three spare BG0 tiles after
 * the 96 font tiles and shown with the font's white (bank 15, index 1). */
#define NATIVE_VERSION_LABEL "V 0.9.4"
static void version_label(void){
 static const uint8_t glyphs[][5]={ /* rows, bit2 = leftmost column */
  {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},{7,4,7,1,7},{7,4,7,5,7},{7,1,1,2,2},{7,5,7,5,7},{7,5,7,1,7},
  {5,5,5,5,2},{0,0,0,0,2},{0,0,0,0,0}};
 uint32_t rows[8][3]={{0}};unsigned x=2;
 for(const char*c=NATIVE_VERSION_LABEL;*c;c++){
  unsigned g=*c>='0'&&*c<='9'?(unsigned)(*c-'0'):*c=='V'?10:*c=='.'?11:12,w=*c=='.'?1:*c==' '?1:3;
  for(unsigned r=0;r<5;r++)for(unsigned b=0;b<w;b++){
   unsigned on=w==1?(glyphs[g][r]>>1)&1:(glyphs[g][r]>>(2-b))&1,px=x+b;
   if(on&&px<24)rows[r+2][px>>3]|=1u<<((px&7)*4);
  }
  x+=w+1;
 }
 volatile uint32_t*t=(volatile uint32_t*)(0x0600c000+96*32);
 for(unsigned tile=0;tile<3;tile++)for(unsigned r=0;r<8;r++)t[tile*8+r]=rows[r][tile];
 volatile uint16_t*m=(volatile uint16_t*)0x0600f800;
 for(unsigned i=0;i<3;i++)m[19*32+i]=0xf000+96+i;
}
/* Two copies of the existing glyphs. Only the options panel is opaque. */
static void menu_tiles(unsigned options){
 volatile uint32_t *dst=(volatile uint32_t*)(0x0600c000+100*32);
 const uint32_t *src=(const uint32_t*)(hud_font+32*32);
 for(unsigned i=0;i<64*8;i++){
  uint32_t ink=src[i],paper=options?0x33333333u-3*ink:0;
  dst[i]=paper|ink;dst[i+64*8]=paper|(ink<<1);
 }
 R16(0x050001e4)=0x02ff;R16(0x050001e6)=0x1084;
}
static void label(unsigned x,unsigned y,const char*s,unsigned gold){
 volatile uint16_t *map=(volatile uint16_t*)0x0600f800;
 for(;*s&&x<30;x++,s++)map[y*32+x]=0xf064+64*gold+(*s-32);
}
void native_frontend_menu(unsigned row,unsigned options){
 if(!options){
  label(11,16,"1P START",row==0);label(11,17,"2P START",row==1);
  label(12,18,"OPTION",row==2);return;
 }
 const char *level=native_options.flash==FLASH_LOW?"LOW ":native_options.flash?"FULL":"OFF ";
 char brightness[]="1 / 5";brightness[0]='0'+native_options.brightness;
 char difficulty[]="LEVEL 4";difficulty[6]='1'+native_options.difficulty;
 label(10,9,"- OPTION -",1);
 for(unsigned i=0;i<OPT_COUNT;i++)label(2,11+i*2,row==i?">":" ",row==i);
 label(4,11,"DIFFICULTY",row==OPT_DIFFICULTY);label(21,11,difficulty,row==OPT_DIFFICULTY);
 label(4,13,"AUTO FIRE",row==OPT_AUTO);label(21,13,native_options.autofire?"ON ":"OFF",row==OPT_AUTO);
 label(4,15,"BRIGHTNESS",row==OPT_BRIGHTNESS);label(21,15,brightness,row==OPT_BRIGHTNESS);
 label(4,17,"SCREEN FLASH",row==OPT_FLASH);label(21,17,level,row==OPT_FLASH);
 label(4,19,"LEFT/RIGHT    B: BACK",0);
}
void native_frontend_link_progress(unsigned percent){if(percent>100)percent=100;number(13,15,percent,3,0);text(16,15,"%");}
void native_frontend_show(enum NativeFrontendScreen screen,unsigned selection,const struct HighScoreRecord*table,unsigned detail){
 R16(0x04000000)=128;R16(0x04000050)=0;R16(0x04000054)=0;
 for(unsigned i=0;i<128;i++)((volatile uint16_t*)0x07000000)[i*4]=0x200;
 copy(hud_font,0x0600c000,96*32);
 for(unsigned i=0;i<1024;i++)((volatile uint16_t*)0x0600f800)[i]=0;
 for(unsigned i=0;i<8;i++)R16(0x04000010+i*2)=0;
 R16(0x04000008)=0x1f0c;R16(0x05000000)=0;R16(0x050001e2)=0x7fff;
 unsigned display=0x0140;
 switch(screen){
 case NFRONT_TITLE:{
  m1_runtime_load(2);
  copy(title_palette,0x05000000,512);native_inflate(title_tiles,(void*)0x06000000,28864,1);native_inflate(title_maps,(void*)0x0600e000,6144,1);
  R16(0x05000000)=0; /* Transparent backdrop must not expose asset magenta. */
  R16(0x050001e2)=0x7fff;R16(0x0400000a)=0x1e01;R16(0x0400000c)=0x1d02;R16(0x0400000e)=0x1c03;display=0x0f40;
  unsigned options=selection>=TITLE_COUNT;menu_tiles(options);
  native_title_colors(title_palette,(volatile uint16_t*)0x05000000);
  if(options)for(unsigned y=9;y<20;y++)label(0,y,"                              ",0);
  else{label(4,19,"(C)1996 NAZCA CORPORATION",0);version_label();}
  native_frontend_menu(native_menu_row(selection),options);
  if(detail&&!options)text(10,15,"2P LINK OK");
  break;
 }
 case NFRONT_CONTROLS:
  text(9,2,"HOW TO PLAY");text(3,5,"D-PAD   MOVE / AIM");text(3,7,"A       JUMP");text(3,9,"B       FIRE");text(3,11,"R       GRENADE");text(3,13,"START   PAUSE / CONTINUE");text(3,15,"L+R     WIRELESS TITLE");text(2,17,"A: TUTORIAL   B: TITLE");break;
 case NFRONT_RANKING:
  text(9,1,"HIGH SCORES");text(2,3,"RANK   NAME      SCORE");
  if(table)for(unsigned i=0;i<10;i++){
   number(3,5+i,table[i].rank,2,0);char name[4];for(unsigned j=0;j<3;j++)name[j]=glyph(table[i].name[j]);name[3]=0;
   text(10,5+i,name);number(18,5+i,table[i].packed_score,8,1);
  }text(9,18,"B: TITLE");break;
 case NFRONT_RADIO:
  text(5,3,"WIRELESS ADAPTER");
  if(!detail){text(4,7,"A     HOST AS MARCO");text(4,9,"START JOIN AS TARMA");}
  else if(detail==1)text(4,8,"WAITING FOR PLAYER 2");
  else if(detail==2)text(5,8,"SEARCHING FOR HOST");
  else if(detail==3){text(6,7,"PLAYER 2 READY");text(6,10,"A  START GAME");}
  else if(detail==4)text(5,8,"WAITING FOR HOST");
  else {text(4,7,"CHECK YOUR ADAPTER");text(4,10,"A OR START TO RETRY");}
  text(5,15,"B  RETURN TO TITLE");break;
 case NFRONT_LINK_WAIT:
  text(7,3,"2 PLAYER LINK");text(6,7,"CONNECTED AS 2P");text(5,10,"WAITING FOR MASTER");text(3,14,"GAME STARTS AUTOMATICALLY");break;
 case NFRONT_LINK_SYNC:
  text(7,3,"2 PLAYER LINK");text(8,8,"SYNCHRONIZING");text(4,12,"PLEASE KEEP CONNECTED");native_frontend_link_progress(0);break;
 case NFRONT_LINK_ERROR:{
  text(7,3,"LINK STOPPED");const char*reason=detail==3?"PARTNER LEFT":detail==4?"CONNECTION LOST":detail==5?"VERSIONS DO NOT MATCH":detail==6?"GAME STATES DIFFER":"TRANSFER ERROR";
  if(detail==5)switch(native_link_diagnostic.code){
   case 1:reason="LINK PROTOCOL DIFFERS";break;
   case 2:reason="PLAYER ROLE CONFLICT";break;
   case 4:reason="SESSION ID DIFFERS";break;
   case 5:reason="LINK SETTINGS DIFFER";break;
   case 6:reason="PACKET SIZE DIFFERS";break;
  }
  text(3,6,reason);text(2,8,"LINK CODE:");number(17,8,native_link_diagnostic.code,2,0);
  text(2,9,"SLOT LOCAL/PEER:");number(19,9,native_link_diagnostic.local_slot,2,1);number(23,9,native_link_diagnostic.peer_slot,2,1);
  text(2,10,"SIO INIT/LAST:");number(17,10,native_link_diagnostic.sio_initial,4,1);number(22,10,native_link_diagnostic.sio_last,4,1);
  text(2,11,"EXPECTED:");number(13,11,native_link_diagnostic.expected,8,1);
  text(2,12,"RECEIVED:");number(13,12,native_link_diagnostic.actual,8,1);
  text(2,13,"WORDS:");number(13,13,native_link_diagnostic.words,2,0);
  text(6,17,"A: RETRY  B: TITLE");break;
 }
 case NFRONT_RETURN:text(7,7,"RETURNING TO TITLE");break;
 case NFRONT_ERROR:
  text(6,4,"GAME STOPPED");text(4,8,"DETAIL");number(12,8,detail,8,1);text(5,15,"B: RETURN TO TITLE");break;
 }
 R16(0x04000000)=display;
}
