#ifndef RADIO_PACKET_H
#define RADIO_PACKET_H
#include <stdint.h>
/* Both directions use the client's 16 byte RFU limit. Small input packets
 * travel unchanged, HELLO and frame zero repeat until peer acknowledgement. */
struct RadioRx {uint16_t id,mask,words;};
static inline void radio_pack(const uint16_t*p,unsigned n,unsigned*part,uint16_t out[8]){
 for(unsigned i=0;i<8;i++)out[i]=0;
 if(n<=8){for(unsigned i=0;i<n;i++)out[i]=p[i];*part=0;return;}
 unsigned j=*part;
 if(j*6>=n)j=0;
 out[0]=0xd000|(n<<4)|j;out[1]=p[n-1];
 for(unsigned i=0;i<6&&j*6+i<n;i++)out[2+i]=p[j*6+i];
 *part=(j+1)*6>=n?0:j+1;
}
static inline unsigned radio_unpack(struct RadioRx*r,const uint16_t in[8],uint16_t*p){
 if(in[0]==0x4d53&&(in[1]==6||in[1]==8)){
  for(unsigned i=0;i<in[1];i++)p[i]=in[i];
  r->mask=0;return in[1];
 }
 unsigned n=(in[0]>>4)&255,j=in[0]&15;
 if((in[0]&0xf000)!=0xd000||(n!=20&&n!=58)||j*6>=n)return 0;
 if(r->id!=in[1]||r->words!=n){r->mask=0;r->id=in[1];r->words=n;}
 for(unsigned i=0;i<6&&j*6+i<n;i++)p[j*6+i]=in[2+i];
 r->mask|=1u<<j;
 if(r->mask!=(1u<<((n+5)/6))-1)return 0;
 r->mask=0;
 return p[0]==0x4d53&&p[1]==n&&p[n-1]==r->id?n:0;
}
/* ACK is 11 words on the cable. Reconstruct fixed fields and session
 * epoch before verifying its original CRC. Never trust a peer length. */
static inline unsigned radio_encode(const uint16_t*p,unsigned n,unsigned*part,uint16_t out[40]){
 if(n==11&&p[2]==0x5341){
  out[0]=p[2];out[1]=p[3];for(unsigned i=0;i<6;i++)out[i+2]=p[i+5];return 8;
 }
 if(n>=12&&n<=40&&p[2]==0x5344){
  for(unsigned i=0;i<40;i++)out[i]=i<n?p[i]:0;
  return 40;
 }
 radio_pack(p,n,part,out);return 8;
}
static inline unsigned radio_decode(struct RadioRx*r,const uint16_t*in,unsigned words,uint32_t epoch,uint16_t*p){
 if(words==40){
  if(in[0]!=0x4d53||in[1]<12||in[1]>40||in[2]!=0x5344)return 0;
  for(unsigned i=0;i<in[1];i++)p[i]=in[i];
  r->mask=0;return p[1];
 }
 if(words!=8)return 0;
 if(in[0]==0x5341){
  p[0]=0x4d53;p[1]=11;p[2]=in[0];p[3]=in[1];p[4]=epoch>>16;
  for(unsigned i=0;i<6;i++)p[i+5]=in[i+2];
  r->mask=0;return 11;
 }
 return radio_unpack(r,in,p);
}
#endif
