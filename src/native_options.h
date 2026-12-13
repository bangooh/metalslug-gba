#ifndef NATIVE_OPTIONS_H
#define NATIVE_OPTIONS_H
#include <stdint.h>
enum { FLASH_OFF, FLASH_LOW, FLASH_FULL };
struct NativeOptions { uint8_t autofire,brightness,flash; };
void native_title_colors(const uint16_t*,volatile uint16_t*);
extern struct NativeOptions native_options;
static inline void native_option_change(struct NativeOptions *o,unsigned row,int delta){
 if(row==0)o->autofire^=1;
 if(row==1)o->brightness=1+(o->brightness+4+delta)%5;
 if(row==2)o->flash=(o->flash+3+delta)%3;
}
#endif
