"""Neo Geo C/S ROM bitplane decoders; reads caller-supplied bytes only."""
import numpy as np

def spr_decode(odd,even):
 if len(odd)!=len(even) or len(odd)%64:raise ValueError('Invalid C-ROM pair')
 a=np.frombuffer(odd,np.uint8).reshape(-1,4,8,2)
 b=np.frombuffer(even,np.uint8).reshape(-1,4,8,2)
 planes=np.concatenate([a,b],axis=-1)
 bits=(planes[...,None]>>np.arange(8))&1
 pixels=(bits*(1<<np.arange(4))[:,None]).sum(axis=-2).astype(np.uint8)
 return pixels[:,[2,0,3,1]].reshape(-1,2,2,8,8).transpose(0,1,3,2,4).reshape(-1,16,16)

def fix_decode(data):
 if len(data)%32:raise ValueError('Invalid S-ROM')
 d=np.frombuffer(data,np.uint8).reshape(-1,32);out=np.zeros((len(d),8,8),np.uint8)
 for x,o in ((4,0),(6,8),(0,16),(2,24)):
  out[:,:,x]=d[:,o:o+8]&15;out[:,:,x+1]=d[:,o:o+8]>>4
 return out
