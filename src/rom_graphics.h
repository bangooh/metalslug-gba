#ifndef ROM_GRAPHICS_H
#define ROM_GRAPHICS_H
#include <stdint.h>
/* Only the cartridge build uses these lossless tables. Host oracles can
 * still exercise the original input arrays independently. */
#ifdef ROM_GRAPHICS
extern const uint16_t rom_lookup[],rom_lookup_index[],rom_opacity[],rom_opacity_index[];
extern const uint16_t rom_pages[],rom_origin[],rom_frag_lo[];
extern const uint8_t rom_frag_hi[];
static inline unsigned bg_tile_index(unsigned i){
 return rom_lookup[rom_lookup_index[i>>7]*128u+(i&127)];
}
static inline unsigned bg_opacity_index(unsigned i){
 return rom_opacity[rom_opacity_index[i>>4]*16u+(i&15)];
}
static inline unsigned bg_fragment(unsigned base,unsigned pos){
 unsigned i=base+pos;
 return rom_frag_lo[i]|(((rom_frag_hi[i>>2]>>((i&3)*2))&3u)<<16);
}
static inline unsigned bg_cell_origin(unsigned i){
 unsigned v=rom_origin[i];
 return (v&511)*3u|((v>>9)*3u<<16);
}
#define BG_PAGE(i) rom_pages[i]
#else
#define bg_tile_index(i) native_bg_lookup[i]
#define bg_opacity_index(i) native_bg_base_opacity[i]
#define bg_fragment(base,pos) native_bg_fragments[(base)/9][pos]
#define bg_cell_origin(i) native_bg_cell_origins[i]
#define BG_PAGE(i) native_bg_map_pages[i]
#endif
#endif
