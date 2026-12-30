"""Compile M3/M6 direct patch cells after the final M3 ID remap."""
from pathlib import Path
import re, struct
G = Path(__file__).resolve().parents[1]/'generated'

def compile_patch(m):
    root = G/f'm{m}-cartridge'
    text = (G/f'm{m}-assets.c').read_text()
    body = re.search(rf'm{m}_ops\[\]=\{{(.*?)\}};', text, re.S)[1]
    ops = [tuple(map(int, row.split(','))) for row in re.findall(r'\{([^{}]+)\}', body)]
    if len(ops) >= 16384:
        raise ValueError("Patch opcode space exhausted")
    words = list(struct.iter_unpack('<H', (root/'patches.bin').read_bytes()))
    output = bytearray()
    direct = paired = 0
    for (op,) in words:
        replacement = ops[op][2]
        if replacement != 65535:
            if replacement >= 32768:
                raise ValueError("Replacement exceeds tagged tile space")
            op = 32768 | replacement
            direct += 1
        elif ops[op][1] in (1, 2) and ops[op][0] < 8192:
            offset, count, _ = ops[op]
            op = 0x4000 | ((count-1)<<13) | offset
            paired += 1
        output.extend(struct.pack('<H', op))
    (root/'collapse.bin').write_bytes(output)
    asm = G.parent/f'm1_native/m{m}_assets.S'
    asm.write_text(asm.read_text().replace(f'm{m}-cartridge/patches.bin', f'm{m}-cartridge/collapse.bin'))
    print(f'M{m} direct cells {direct}/{len(words)} small transitions {paired}')

def compile_velocity():
    text = (G/'boss-programs.c').read_text()
    body = re.search(r'boss_trig\[2\]\[256\]=\{(.*?)\};', text, re.S)[1]
    y, x = [list(map(int, row.split(','))) for row in re.findall(r'\{([^{}]+)\}', body)]
    def signed(v):
        return (v+32768)%65536-32768
    lines = ['static const int16_t launch[2][64][2] = {']
    for base in (32,80):
        lines.append('{')
        for r in range(64):
            angle = base+(r&62)
            lines.append('{%d,%d},' % (x[angle], signed(y[angle]*((r&7)+1))>>2))
        lines.append('},')
    lines.append('};')
    lines.append('const int16_t fx_signed_speed[1024] = {')
    for n in range(0, 1024, 16):
        lines.append(','.join(str(-i if i&1 else i) for i in range(n,n+16))+',')
    lines.append('};')
    (G/'fx-launch.inc').write_text('\n'.join(lines)+'\n')

if __name__ == '__main__':
    compile_velocity()
    for m in (3,6):
        compile_patch(m)
