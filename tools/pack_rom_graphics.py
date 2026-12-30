"""Pack the final graphics catalogs without modifying their editable inputs."""
import json,re,struct
from pathlib import Path
from array import array
import sys
G=Path(__file__).resolve().parents[1]/'generated'
def require(ok,label):
    if not ok: raise ValueError(label)
def put(name,data):
    p=G/name
    if not p.exists() or p.read_bytes()!=data:p.write_bytes(data)
def body(text,symbol):
    return text.split(symbol+'[')[1].split('};')[0]
def rows(text):
    return [tuple(map(int,item.split(','))) for item in re.findall(r'\{([^{}]+)\}',text)]
def integers(t,b):
    a=array(t,b)
    if sys.byteorder!='little':a.byteswap()
    return a
def pack(t,data):
    a=array(t,data)
    if sys.byteorder!='little':a.byteswap()
    return a.tobytes()
def main():
    asm=[];report={}
    def blob(name,data):
        put(name+'.bin',data)
        asm.append(f'.section .rodata.{name},"a",%progbits\n.balign 4\n.global {name}\n{name}:\n.incbin "generated/{name}.bin"\n')
    def page(name,src,size):
        d={};indices=[]
        for i in range(0,len(src),size):
            part=src[i:i+size].ljust(size,b'\0')
            indices.append(d.setdefault(part,len(d)))
        flat=b''.join(d)
        index=pack('H',indices)
        rebuilt=b''.join(flat[i*size:(i+1)*size] for i in integers('H',index))
        require(rebuilt[:len(src)]==src,name)
        blob(name+'_index',index);blob(name,flat)
        report[name]=[len(src),len(index)+len(flat)]
    page('rom_lookup',(G/'native-bg-lookup.u16').read_bytes(),256)
    page('rom_opacity',(G/'native-background/base-opacity.u16').read_bytes(),32)
    raw=(G/'native-bg-fragments.u32').read_bytes()
    ids=integers('I',raw); hi=bytearray((len(ids)+3)//4)
    lo=pack('H',(n&65535 for n in ids))
    for i,n in enumerate(ids): hi[i//4]|=(n>>16)<<((i&3)*2)
    require(all(n==(v|(((hi[i//4]>>((i&3)*2))&3)<<16)) for i,(n,v) in enumerate(zip(ids,integers('H',lo)))),'fragment roundtrip')
    blob('rom_frag_lo',lo);blob('rom_frag_hi',hi)
    report['fragments']=[len(raw),len(lo)+len(hi)]
    for name,file in [('rom_pages','map-pages'),('rom_origin','cell-origins')]:
        raw=(G/f'native-background/{file}.u32').read_bytes()
        a=integers('I',raw)
        if name=='rom_origin':
            data=pack('H',((n&65535)//3|((n>>16)//3<<9) for n in a))
            restored=pack('I',((v&511)*3|((v>>9)*3<<16) for v in integers('H',data)))
        else:
            data=pack('H',a);restored=pack('I',integers('H',data))
        require(raw==restored,name)
        blob(name,data);report[name]=[len(raw),len(data)]
    # Intern complete ordered sequences. Never reorder chunks inside a map.
    s=(G/'scaled-drawing-data.c').read_text()
    old=rows(body(s,'native_scaled_chunks'))
    masks=rows(body((G/'object-masks.c').read_text(),'native_chunk_masks'))
    require(len(old)==len(masks),'chunk masks')
    source=list(zip(old,masks));out=[];runs={};maps=[]
    def intern(pair):
        i,n=pair
        require(i+n<=len(source),'map range')
        key=tuple(source[i:i+n])
        if key not in runs:runs[key]=len(out);out.extend(key)
        start=runs[key]
        require(tuple(out[start:start+n])==key,'chunk run')
        maps.append((pair,(start,n)))
        return (start,n)
    for name,orig in [('rom_scaled_maps','native_scaled_maps'),('rom_dense_maps','native_dense_maps')]:
        data=b''.join(struct.pack('<HH',*intern(p)) for p in rows(body(s,orig)))
        blob(name,data)
    for file in ['bridge-horizontal','blast-packed']:
        text=(G/(file+'.inc')).read_text()
        text=re.sub(r'\{(\d+),(\d+)\}',lambda m:'{%d,%d}'%intern(tuple(map(int,m.groups()))),text)
        put('rom-'+file+'.inc',text.encode())
    chunks=b''.join(struct.pack('<IhhBBBB',*c) for c,_ in out)
    packed_masks=b''.join(struct.pack('<HH',*m) for _,m in out)
    rebuilt=list(zip(struct.iter_unpack('<IhhBBBB',chunks),struct.iter_unpack('<HH',packed_masks)))
    for (i,n),(j,k) in maps:
        require(n==k and source[i:i+n]==rebuilt[j:j+k],'OBJ decode')
    require(len(out)<65536,'16-bit chunk ids')
    # Reuse the existing chunk array for unflipped origins and offsets.
    placement=bytearray()
    limit=(G/'native-scaled-objects.4bpp').stat().st_size
    for (off,x,y,w,h,shape,size),(low,high) in out:
        require(off%32==0 and off+w*h//2<=limit and shape<3 and size<4,'placement')
        placement.extend(struct.pack('<hhHBB',-x-w,-y-h,low|high,shape<<6,size<<6))
    # Affine bridge at unit X. A set bit denotes a nontransparent
    # palette index in the exact 1D OBJ source row, before any zoom.
    raw=(G/'native-scaled-objects.4bpp').read_bytes()
    bridge=rows((G/'rom-bridge-horizontal.inc').read_text())
    require(len(bridge)==2 and bridge[1][0]==sum(bridge[0]),'bridge span')
    coverage=bytearray()
    for first,n in bridge:
        for (off,x,y,w,h,shape,size),_ in out[first:first+n]:
            require(w<=32 and h in (8,16,32,64),'bridge dimensions')
            for sy in range(64):
                bits=0
                if sy<h:
                    row=off+(sy//8)*w*4+(sy%8)*4
                    for sx in range(w):
                        pixel=raw[row+(sx//8)*32+(sx%8)//2]>>(4*(sx&1))
                        if pixel&15: bits|=1<<sx
                coverage.extend(struct.pack('<I',bits))
    put('bridge-span.h',('#define BRIDGE_FIRST_CHUNK %du\n#define BRIDGE_END_CHUNK %du\n'%(bridge[0][0],sum(bridge[1]))).encode())
    windows=bytearray()
    for zoom in range(257):
        pd=(65536+zoom//2)//zoom if zoom>=3 else 0
        windows.extend(struct.pack('<H',pd))
        for h in (8,16,32,64):
            valid=[y for y in range(h) if 0<=(y-h//2)*pd+h*128<h*256]
            windows.extend((valid[0],valid[-1]+1))
    blob('rom_bridge_rows',coverage)
    blob('rom_bridge_windows',windows)
    report['bridge_visibility']=[0,len(coverage)+len(windows)]
    blob('rom_placement',placement)
    report['placement']=[0,len(placement)]
    blob('rom_chunks',chunks);blob('rom_masks',packed_masks)
    put('rom-count.h',f'#define ROM_CHUNKS {len(out)}u\n'.encode())
    report['OBJ']=[len(old)*16,len(out)*16]
    put('rom-graphics.S',''.join(asm).encode())
    result=dict(bytes=report,maps_checked=len(maps),original_chunks=len(old),packed_chunks=len(out),saved=sum(a-b for a,b in report.values()))
    put('rom-check.json',json.dumps(result,indent=2).encode())
    print(result)
if __name__=='__main__':main()
