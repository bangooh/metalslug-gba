#ifndef FAST_BITS_H
#define FAST_BITS_H
#include <stdint.h>
/* perf: ARM7TDMI has no CLZ; __builtin_ctz calls libgcc ARM code in ROM.
 * De Bruijn lookup, defined for x!=0 exactly like __builtin_ctz. */
static inline unsigned fast_ctz(uint32_t x){
 static const uint8_t t[32]={0,1,28,2,29,14,24,3,30,22,20,15,25,17,4,8,31,27,13,23,21,19,16,7,26,12,18,6,11,5,10,9};
 return t[((x&-x)*0x077CB531u)>>27];
}
#endif
