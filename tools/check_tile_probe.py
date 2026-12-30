"""Prove distinct full-size regular OBJ spans cannot be merged at runtime."""
from pathlib import Path
import re
def check():
    g = Path(__file__).resolve().parents[1]/'generated'
    data = (g/'scaled-drawing-data.c').read_text()
    def rows(text):
        return [tuple(map(int,r.split(','))) for r in re.findall(r'\{([^{}]+)\}',text)]
    def table(name):
        return rows(data.split(name+'[')[1].split('};')[0])
    chunks = table('native_scaled_chunks')
    maps = table('native_scaled_maps')
    # The vertical hull plan is reusable across X only while every
    # chunk is fully inside the horizontal viewport for X in [0,114].
    for (first,count),expected in [(maps[9100*9],5),(table("native_dense_maps")[9100],17)]:
        if count!=expected or first+count>len(chunks):
            raise ValueError("M6 hull layout changed")
        for _,x,y,w,h,shape,size in chunks[first:first+count]:
            if x<0 or x+w>126 or y< -52 or h not in (8,16,32,64):
                raise ValueError("M6 hull crop cache bounds changed")
    maps.extend(rows((g/'blast-packed.inc').read_text().split('blast_packed_maps[]')[1].split('};')[0]))
    spans = set()
    for first,count in maps:
        for i in range(first,first+count):
            offset,_,_,w,h,*_ = chunks[i]
            spans.add((offset,w*h//2))
    raw = (g/'native-scaled-objects.4bpp').read_bytes()
    seen = set()
    end = 0
    for offset,n in sorted(spans):
        if offset<end or offset+n>len(raw):
            raise ValueError('Overlapping or out-of-range regular OBJ spans')
        end = offset+n
        pixels = raw[offset:end]
        if n>32 and pixels in seen:
            raise ValueError('Duplicate regular OBJ pixels outside single tiles')
        seen.add(pixels)
    players = (g/'player.tiles').read_bytes()
    if not spans or len(players)!=35*2048 or any(players[i:i+2048] in seen for i in range(0,len(players),2048)):
        raise ValueError('Unverified OBJ probe assets')
    print('Verified',len(spans),'regular OBJ spans and 35 player frames')
if __name__=='__main__':check()
