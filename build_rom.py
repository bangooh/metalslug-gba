#!/usr/bin/env python3
"""Build locally from the repository and user-supplied mslug.zip/neogeo.zip."""
import argparse,os,shutil,subprocess,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parent

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--rom',type=Path,required=True)
    p.add_argument('--bios',type=Path,required=True)
    p.add_argument('--cc',default='arm-none-eabi-gcc')
    a=p.parse_args()
    sys.path.insert(0,str(ROOT/'tools'))
    from check_original_inputs import check
    check(a.rom,a.bios)
    if not shutil.which(a.cc):
        p.error('Install GNU Arm Embedded GCC, or supply --cc /path/to/arm-none-eabi-gcc')
    for executable in ('gcc','g++'):
        if not shutil.which(executable):p.error('Install a host C/C++ compiler: '+executable)
    source=ROOT/'.work/input'
    modules=source/'assets/tools';modules.mkdir(parents=True,exist_ok=True)
    for name in ('gfx.py','sprites.py'):
        shutil.copy2(ROOT/'tools/neogeo_extract'/name,modules/name)
    env=os.environ.copy();env.setdefault('NATIVE_EXTRA_CFLAGS','-Wno-error=maybe-uninitialized')
    subprocess.run([sys.executable,str(ROOT/'tools/rebuild_verified_assets.py'),
        '--source',str(source),'--rom',str(a.rom.resolve()),'--bios',str(a.bios.resolve()),
        '--cc',a.cc],cwd=ROOT,env=env,check=True)

if __name__=='__main__':main()
