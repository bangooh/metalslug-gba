#!/usr/bin/env python3
"""Execute user-supplied M1/V ROMs with bundled Z80/YMFM extraction cores.

Capture windows are explicit release conversion settings, NOT newly observed
natural endings. No pre-rendered audio or previous GBA ROM is consumed.
"""
import argparse,concurrent.futures,hashlib,json,math,subprocess,zipfile
from pathlib import Path
import numpy as np
from scipy.signal import resample_poly
R=Path(__file__).resolve().parents[1]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--rom',type=Path,required=True);ap.add_argument('--workers',type=int,default=4)
 a=ap.parse_args();a.sample_rate=6000;up,down=27,250
 b=R/'build/full-audio';b.mkdir(parents=True,exist_ok=True);g=R/'generated'
 with zipfile.ZipFile(a.rom)as z:
  names={Path(n).name.split('.')[0]:n for n in z.namelist()}
  for n in ['201-m1','201-v1','201-v2']:(b/(n+'.bin')).write_bytes(z.read(names[n]))
 m=(b/'201-m1.bin').read_bytes()
 if hashlib.md5(m).hexdigest()!='6449db0459bcf7584348792009e8f12c':raise ValueError('Unexpected M1 ROM')
 src=R/'tools/audio_renderer'
 subprocess.run(['gcc','-O2','-c',str(src/'third_party/z80/z80.c'),'-o',str(b/'z80.o')],check=True)
 subprocess.run(['g++','-O2','-std=c++14',str(src/'render.cpp'),*[str(src/'third_party/ymfm'/('ymfm_'+n+'.cpp'))for n in ('opn','adpcm','ssg')],str(b/'z80.o'),'-o',str(b/'capture')],check=True)
 subprocess.run(['g++','-O2','-std=c++14',str(R/'tools/encode_native_audio.cpp'),'-o',str(b/'encode')],check=True)
 pins={'renderer':sha(src/'render.cpp'),'dependencies':{str(p.relative_to(src)):sha(p)for p in sorted((src/'third_party').rglob('*'))if p.is_file()}}
 jobs=json.loads((R/'assets/audio-capture-windows.json').read_text())['assets']
 def convert(job):
  sid,h,music=job['command'],job['header'],job['music'];count=job['samples'];lp=job['loop']
  # Read the actual track and stop tables from the user's original driver ROM.
  tracks=[];pos=h+(1 if music else 9)
  while int.from_bytes(m[pos:pos+4],'little'):
   ptr=int.from_bytes(m[pos:pos+4],'little')
   if ptr>=len(m) or len(tracks)>=22:raise ValueError('Invalid sound header')
   tracks.append(m[pos+4]);pos+=5
  path=b/f'{sid:04x}.raw';events=Path(str(path)+'.events')
  high_count=math.ceil(count*down/up)
  signature=hashlib.sha256((json.dumps(pins,sort_keys=True)+str(job)).encode()).hexdigest();stamp=b/f'{sid:04x}.stamp'
  if not(path.exists()and events.exists()and stamp.exists()and stamp.read_text()==signature):
   subprocess.run([str(b/'capture'),*[str(b/(n+'.bin'))for n in ['201-m1','201-v1','201-v2']],str(path),str(sid),str(high_count)],check=True)
   stamp.write_text(signature)
  raw=np.fromfile(path,'<i2').reshape(-1,2).astype(np.float64).mean(axis=1)
  if len(raw)!=high_count:raise ValueError('Truncated renderer output')
  pcm=np.clip(np.rint(resample_poly(raw,up,down)),-32768,32767).astype('<i2')[:count]
  rawpath=b/f'{sid:04x}.pcm';rawpath.write_bytes(pcm.tobytes());adpcm=b/f'{sid:04x}.ima'
  enc=json.loads(subprocess.check_output([str(b/'encode'),str(rawpath),str(adpcm),str(lp)],text=True));assert enc['samples']==count
  ev=[(s,int(t),int(v))for s,t,v in (l.split()for l in events.read_text().splitlines())]
  start=next(t for s,t,v in ev if s=='C')
  replies=[(min(round((t-start)*up/down),count-1),(v&0x7e)>>1 if v&128 else 255)for s,t,v in ev if s=='R'and start<=t<start+high_count]
  item=dict(command=sid,header=h,music=music,priority=0 if music else m[h+8],tracks=tracks,stop=[]if music else[int.from_bytes(m[h+i:h+i+2],'little')for i in range(0,8,2)],samples=count,loop=lp,**{k:enc[k]for k in ['loop_predictor','loop_index']},replies=replies,source_events_sha256=sha(events),pcm_sha256=sha(rawpath),adpcm_sha256=sha(adpcm))
  print(f'audio {sid:04x}: {count} samples, {len(replies)} replies',flush=True)
  return item,adpcm.read_bytes()
 with concurrent.futures.ThreadPoolExecutor(max_workers=a.workers)as ex:results=list(ex.map(convert,jobs))
 rows=[];events=[];blob=bytearray()
 for item,data in sorted(results,key=lambda r:r[0]['command']):
  item['offset']=len(blob);item['first_event']=len(events);events.extend(item['replies']);blob.extend(data);rows.append(item)
 (g/'native-audio.ima').write_bytes(blob)
 h='''#ifndef NATIVE_AUDIO_DATA_H\n#define NATIVE_AUDIO_DATA_H\n#include <stdint.h>\nstruct NativeAudioAsset {uint32_t offset,samples,loop;uint16_t command,first_event,event_count,stop[4];int16_t loop_predictor;uint8_t loop_index,music,group,track_count,priority[8];};\nstruct NativeAudioEvent {uint32_t sample;uint8_t value;};\n'''
 h+=f'#define NATIVE_AUDIO_SAMPLE_RATE {a.sample_rate}\n#define NATIVE_AUDIO_ASSET_COUNT {len(rows)}\n#define NATIVE_AUDIO_BYTES {len(blob)}\nextern const struct NativeAudioAsset native_audio_assets[{len(rows)}];\nextern const struct NativeAudioEvent native_audio_events[{len(events)}];\nextern const uint8_t native_audio_data[NATIVE_AUDIO_BYTES];\nextern const uint16_t native_audio_fade_steps[256];\n#endif\n'
 (g/'native-audio-data.h').write_text(h)
 c='#include "native-audio-data.h"\nconst struct NativeAudioAsset native_audio_assets[]={\n'
 for r in rows:
  c+='{'+','.join(str(r[k])for k in ['offset','samples','loop','command','first_event'])+f',{len(r["replies"])},{{'+','.join(map(str,r['stop']or[0]*4))+'},'+f'{r["loop_predictor"]},{r["loop_index"]},{int(r["music"])},{r["priority"]},{len(r["tracks"])},{{'+','.join(map(str,(r['tracks']+[0]*8)[:8]))+'}},\n'
 c+='};\nconst struct NativeAudioEvent native_audio_events[]={'+','.join('{'+f'{t},{v}'+'}'for t,v in events)+'};\n'
 #4F88: CPL index applies to the pointer? Read byte at1500+original A's log index.
 # The source LD L,(HL) uses HL=1500+input; CPL A is unused. Preserve that!
 fades=[65535]+[m[0x1500+i]*16 for i in range(1,256)]
 c+='const uint16_t native_audio_fade_steps[]={'+','.join(map(str,fades))+'};\n';(g/'native-audio-data.c').write_text(c)
 report=dict(sample_rate=a.sample_rate,resample_ratio=[up,down],format='mono IMA 4-bit; individual sounds premixed offline',capture_recipe=sha(R/'assets/audio-capture-windows.json'),
  rom_sha256={n:sha(b/(n+'.bin'))for n in ['201-m1','201-v1','201-v2']},pins=pins,assets=rows,bytes=len(blob),
  limitations=['GBA premixed-voice adaptation, not per-YM-channel synthesis; music/effect channel stealing differs.',
   'Replies captured from driver execution; duration and loop positions retained from historical extraction windows.',
   'Independent renderer: audio samples and ROM hash differ from the historical v0.9.0 release.',
   f'{a.sample_rate} Hz mono IMA changes fidelity/stereo. Random timbre inside a sound is captured once.',
   'Native07/08 uses extracted M1 curves/envelope and premixed resampling; pitch changes with rate. See native-audio-tempo-source.json.',
   'No gameplay/emulator regression/performance tests performed; these are offline asset extraction records.'])
 (g/'native-audio-source.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps({'assets':len(rows),'bytes':len(blob),'replies':len(events)}))
if __name__=='__main__':main()
