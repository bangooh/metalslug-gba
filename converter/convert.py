#!/usr/bin/env python3
"""English graphical/command-line front end for the bundled source builder."""
import argparse, hashlib, importlib.util, os, queue, shutil, subprocess, sys, threading
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]

def check(game, bios, cc):
    sys.path.insert(0, str(ROOT / 'tools'))
    from check_original_inputs import check as verify
    verify(Path(game), Path(bios))
    for name in (cc, 'gcc', 'g++'):
        if not shutil.which(name):
            raise ValueError('Compiler not found: ' + name + '. See CONVERTER.md.')
    for name in ('PIL', 'numpy', 'scipy', 'unicorn', 'capstone'):
        if importlib.util.find_spec(name) is None:
            raise ValueError('Missing Python package: ' + name + '. Run Convert.sh first.')

def build(game, bios, cc, emit):
    check(game, bios, cc)
    command = [sys.executable, '-u', str(ROOT / 'build_rom.py'), '--rom', str(Path(game).resolve()),
               '--bios', str(Path(bios).resolve()), '--cc', cc]
    with (ROOT / 'converter.log').open('w', encoding='utf-8') as log:
        with subprocess.Popen(command, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True, errors='replace', bufsize=1) as proc:
            for line in proc.stdout:
                log.write(line); log.flush(); emit(line.rstrip())
            if proc.wait():
                raise RuntimeError('Conversion failed. See converter.log for details.')
    version = (ROOT / 'VERSION').read_text().strip()
    src = ROOT / 'dist' / ('metal-slug-gba-native-v' + version + '.gba')
    out = ROOT / 'dist' / ('MetalSlug-v' + version + '-AutoFire-4Hz.gba')
    shutil.copyfile(src, out)
    digest = hashlib.sha256(out.read_bytes()).hexdigest()
    out.with_suffix('.gba.sha256').write_text(digest + '  ' + out.name + '\n')
    emit('SUCCESS: ' + str(out)); emit('SHA-256: ' + digest)

def gui():
    import tkinter as tk
    from tkinter import filedialog, messagebox, scrolledtext
    win = tk.Tk(); win.title('Metal Slug GBA Converter - 0.9.1 / Auto fire 4 Hz')
    win.geometry('780x520'); win.columnconfigure(1, weight=1); win.rowconfigure(5, weight=1)
    game = tk.StringVar(value=str(ROOT / 'mslug.zip'))
    bios = tk.StringVar(value=str(ROOT / 'neogeo.zip'))
    cc = tk.StringVar(value=os.environ.get('ARM_CC', 'arm-none-eabi-gcc'))
    def browse(var, archive):
        path = filedialog.askopenfilename(filetypes=[('ZIP archive','*.zip')] if archive else [('All files','*')])
        if path: var.set(path)
    for row, (label, var) in enumerate([('Game ZIP',game),('BIOS ZIP',bios),('ARM GCC',cc)]):
        tk.Label(win,text=label).grid(row=row,column=0,padx=8,pady=8)
        tk.Entry(win,textvariable=var).grid(row=row,column=1,sticky='ew')
        tk.Button(win,text='Browse',command=lambda v=var,a=row<2:browse(v,a)).grid(row=row,column=2,padx=8)
    tk.Label(win,text='Supply your own original ZIPs. Conversion may take several minutes.').grid(row=3,columnspan=3)
    output = scrolledtext.ScrolledText(win, wrap='word', state='disabled')
    output.grid(row=5,columnspan=3,sticky='nsew',padx=8,pady=8)
    events = queue.Queue(); running = [False]
    def start():
        if running[0]: return
        args = (game.get(),bios.get(),cc.get())
        running[0]=True; button.configure(state='disabled')
        def work():
            try: build(*args, lambda line: events.put(('text',line)))
            except Exception as e: events.put(('text','ERROR: '+str(e)))
            finally: events.put(('done',''))
        threading.Thread(target=work,daemon=True).start()
    button=tk.Button(win,text='Build GBA ROM',command=start); button.grid(row=4,columnspan=3,pady=8)
    def poll():
        try:
            while True:
                kind,text=events.get_nowait()
                if kind=='done': running[0]=False;button.configure(state='normal')
                else:
                    output.configure(state='normal');output.insert('end',text+'\n');output.see('end');output.configure(state='disabled')
        except queue.Empty: pass
        win.after(100,poll)
    def close():
        if running[0]: messagebox.showinfo('Conversion running','Please wait for the conversion to finish.')
        else: win.destroy()
    win.protocol('WM_DELETE_WINDOW',close);poll();win.mainloop()

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rom',type=Path);parser.add_argument('--bios',type=Path)
    parser.add_argument('--cc',default=os.environ.get('ARM_CC','arm-none-eabi-gcc'))
    parser.add_argument('--check',action='store_true');parser.add_argument('--console',action='store_true')
    args=parser.parse_args()
    try:
        if args.rom or args.bios or args.check or args.console:
            game=args.rom or ROOT/'mslug.zip';bios=args.bios or ROOT/'neogeo.zip'
            if args.check: check(game,bios,args.cc);print('Preflight passed. No ROM was built.')
            else: build(game,bios,args.cc,print)
        else: gui()
    except Exception as e: print('ERROR: '+str(e),file=sys.stderr);return 1
    return 0
if __name__=='__main__':sys.exit(main())
