"""Local P-ROM map and C-ROM tile access for cinematic conversion."""
import struct
from pathlib import Path
import numpy as np
import gfx
ROOT=Path(__file__).resolve().parents[2]
class PRom:
 def __init__(self):self.d=(ROOT/'build/mslug_prom.bin').read_bytes()
 def offset(self,a):return a if a<0x100000 else a-0x100000
 def W(self,a):return struct.unpack_from('>H',self.d,self.offset(a))[0]
class Tiles:
 def __init__(self):self.banks={}
 def get(self,index):
  bank=index//65536
  if bank not in (0,1):raise ValueError('Invalid tile bank')
  if bank not in self.banks:
   self.banks[bank]=gfx.spr_decode((ROOT/f'rom/201-c{bank*2+1}.bin').read_bytes(),(ROOT/f'rom/201-c{bank*2+2}.bin').read_bytes())
  return self.banks[bank][index%65536]
def compose(p,tiles,parts):
 cells=[]
 for address,flags,dx,dy in parts:
  if flags!=8:raise ValueError('Only unflipped cinematic source maps are supported')
  at=p.offset(address);count,attr=p.d[at:at+2];at+=2
  for _ in range(count):
   x,y,w,h=struct.unpack_from('>hhBB',p.d,at);at+=6
   for col in range(w):
    for row in range(h):
     tid=struct.unpack_from('>H',p.d,at)[0]|((attr>>4)<<16);at+=2
     cells.append((x+col*16+dx,-y+row*16-dy,tid,False,False))
 if not cells:return [],(0,0,0,0)
 return cells,(min(c[0] for c in cells),min(c[1] for c in cells),max(c[0]+16 for c in cells),max(c[1]+16 for c in cells))
