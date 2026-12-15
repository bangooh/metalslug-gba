#ifndef NATIVE_OPTIONS_H
#define NATIVE_OPTIONS_H
#include <stdint.h>
enum { FLASH_OFF, FLASH_LOW, FLASH_FULL };
enum { OPT_DIFFICULTY, OPT_AUTO, OPT_BRIGHTNESS, OPT_FLASH, OPT_COUNT };
enum { DEFAULT_RANK=3, TITLE_COUNT=3 };
struct NativeOptions { uint8_t autofire,brightness,flash,difficulty; };
#define NATIVE_OPTIONS_DEFAULT {0,1,FLASH_LOW,DEFAULT_RANK}
static inline unsigned native_menu_row(unsigned selection){
 return selection<TITLE_COUNT?selection:selection-TITLE_COUNT;
}
static inline unsigned native_menu_move(unsigned selection,int up){
 unsigned base=selection<TITLE_COUNT?0:TITLE_COUNT;
 unsigned count=base?OPT_COUNT:TITLE_COUNT;
 return base+(native_menu_row(selection)+(up?count-1:1))%count;
}
void native_title_colors(const uint16_t*,volatile uint16_t*);
extern struct NativeOptions native_options;
static inline void native_option_change(struct NativeOptions *o,unsigned row,int delta){
 if(row==OPT_DIFFICULTY)o->difficulty=(o->difficulty+8+delta)%8;
 if(row==OPT_AUTO)o->autofire^=1;
 if(row==OPT_BRIGHTNESS)o->brightness=1+(o->brightness+4+delta)%5;
 if(row==OPT_FLASH)o->flash=(o->flash+3+delta)%3;
}
#endif
