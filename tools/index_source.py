#!/usr/bin/env python3
"""Recreate symbolic animation catalogs directly from the checked P-ROM.

The retained names and addresses are extraction metadata, not cached game data.
"""
import argparse,hashlib,json,struct
from pathlib import Path
R=Path(__file__).resolve().parents[1]
def main():
 p=argparse.ArgumentParser();p.add_argument('--source',type=Path,required=True);a=p.parse_args()
 raw=(a.source/'build/mslug_prom.bin').read_bytes();meta=json.loads((R/'assets/source-symbols.json').read_text())
 if hashlib.sha256(raw).hexdigest()!=meta['prom_sha256']:raise ValueError('P-ROM fingerprint mismatch')
 tables=[]
 for t in meta['tables']:
  at=t['address'];off=at if at<0x100000 else at-0x100000;ptr=struct.unpack_from('>10I',raw,off)
  if not all(0x279000<=v<0x290000 for v in ptr):raise ValueError('Invalid animation table')
  tables.append(dict(t,streams=[list(ptr[:5]),list(ptr[5:])]))
 (R/'generated/source-index.json').write_text(json.dumps(dict(prom_sha256=meta['prom_sha256'],routines=meta['routines'],provenance='symbol metadata retained; ROM contents read locally'),indent=2)+'\n')
 (R/'generated/player-source-catalog.json').write_text(json.dumps(dict(prom_sha256=meta['prom_sha256'],weapons=['pistol','shotgun','flame','rocket','hmg'],actors=['marco','tarma'],tables=tables),indent=2)+'\n')
 print('Read',len(tables),'animation tables from the original P-ROM')
if __name__=='__main__':main()
