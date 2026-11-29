// Original-ROM sound extraction using MIT Z80 and BSD YMFM cores.
#include "third_party/ymfm/ymfm_opn.h"
extern "C" {
#include "third_party/z80/z80.h"
}
#include <vector>
#include <fstream>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstdint>
#include <cmath>

static std::vector<uint8_t> load(const char*p){std::ifstream f(p,std::ios::binary);if(!f)std::abort();return {std::istreambuf_iterator<char>(f),{}};}
struct Board:ymfm::ymfm_interface {
 z80 cpu{};ymfm::ym2610 chip;std::vector<uint8_t> m,v;uint8_t ram[2048]{};uint32_t bank[4]={0xf000,0xe000,0xc000,0x8000};
 uint64_t now=0,busy=0;int64_t timers[2]={-1,-1};bool irq=false,nmi=false;uint8_t latch=0;FILE*events=nullptr;uint64_t sample=0;
 Board(std::vector<uint8_t> mm,std::vector<uint8_t> vv):chip(*this),m(mm),v(vv){z80_init(&cpu);cpu.userdata=this;cpu.read_byte=rd;cpu.write_byte=wr;cpu.port_in=in;cpu.port_out=out;chip.set_fidelity(ymfm::OPN_FIDELITY_MIN);chip.reset();}
 static Board& B(z80*z){return *(Board*)z->userdata;}
 static uint8_t rd(void*x,uint16_t a){auto&b=*(Board*)x;if(a>=0xf800)return b.ram[a-0xf800];uint32_t p=a;if(a>=0xf000)p=b.bank[0]+(a&0x7ff);else if(a>=0xe000)p=b.bank[1]+(a&0xfff);else if(a>=0xc000)p=b.bank[2]+(a&0x1fff);else if(a>=0x8000)p=b.bank[3]+(a&0x3fff);return b.m[p%b.m.size()];}
 static void wr(void*x,uint16_t a,uint8_t v){if(a>=0xf800)((Board*)x)->ram[a-0xf800]=v;}
 static uint8_t in(z80*z,uint8_t p){auto&b=B(z);if(p==0)return b.latch;if(p>=4&&p<=7)return b.chip.read(p-4);if(p>=8&&p<=11){unsigned n=p-8;b.bank[n]=(z->b<<(11+n))&(b.m.size()-1);return 0;}return 0;}
 static void out(z80*z,uint8_t p,uint8_t v){auto&b=B(z);if(p>=4&&p<=7)b.chip.write(p-4,v);else if(p==8)b.nmi=true;else if(p==0x18)b.nmi=false;else if(p==0)b.latch=0;else if(p==12&&b.events)fprintf(b.events,"R %llu %u\n",(unsigned long long)b.sample,v);}
 void ymfm_set_timer(uint32_t n,int32_t duration)override{timers[n]=duration<0?-1:int64_t(now)+duration;}
 void ymfm_set_busy_end(uint32_t n)override{busy=now+n;}
 bool ymfm_is_busy()override{return now<busy;}
 void ymfm_update_irq(bool a)override{irq=a;}
 uint8_t ymfm_external_read(ymfm::access_class type,uint32_t a)override{return v[a%v.size()];}
 void expire(){for(int n=0;n<2;n++)if(timers[n]>=0&&now>=uint64_t(timers[n])){auto current=now;now=timers[n];timers[n]=-1;m_engine->engine_timer_expired(n);now=current;}}
 void step(uint64_t target){
  while(cpu.cyc<target){
   now=cpu.cyc*2;expire();cpu.int_pending=irq;cpu.int_data=0xff;z80_step(&cpu);
  }
 }

};
int main(int argc,char**argv){
 if(argc!=7){fprintf(stderr,"usage: capture M1 V1 V2 output command samples\n");return 2;}
 auto m=load(argv[1]),v=load(argv[2]),v2=load(argv[3]);
 if(m.size()!=131072||v.size()!=4194304||v2.size()!=4194304)return 2;
 v.insert(v.end(),v2.begin(),v2.end());Board b(m,v);
 FILE*f=fopen(argv[4],"wb");std::string ep=std::string(argv[4])+".events";
 b.events=fopen(ep.c_str(),"w");if(!f||!b.events)return 2;
 unsigned sid=strtoul(argv[5],0,0),samples=strtoul(argv[6],0,0);
 // Stable command spacing in units of the exact 8 MHz / 144 output clock.
 const unsigned warm=55555,gap=5555,start=warm+(sid>=32?gap:0);
 fprintf(b.events,"C %u %u\n",start,sid);
 for(unsigned s=0;s<start+samples;s++){
  b.sample=s;
  if(s==warm||(sid>=32&&s==start)){
   b.latch=(s==warm&&sid>=32)?sid>>8:sid&255;z80_gen_nmi(&b.cpu);
  }
  b.step(uint64_t(s+1)*72);
  ymfm::ym2610::output_data o;b.chip.generate(&o);
  int l=std::max(-32768,std::min(32767,o.data[0]+o.data[2]));
  int r=std::max(-32768,std::min(32767,o.data[1]+o.data[2]));
  if(s>=start){
   int16_t q[2]={(int16_t)lrint(l*0.98),(int16_t)lrint(r*0.98)};
   // Write little-endian PCM explicitly, independently of host byte order.
   uint8_t bytes[4]={(uint8_t)q[0],(uint8_t)(q[0]>>8),(uint8_t)q[1],(uint8_t)(q[1]>>8)};
   if(fwrite(bytes,1,4,f)!=4)return 3;
  }
 }
 return fclose(f)||fclose(b.events)?3:0;
}
