#!/usr/bin/env python3
"""Clean-compile repository sources using a separately supplied recovery pack."""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import stat
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parent
PACK_SHA256 = '5659414a7b61915fa047e9cb787e2095f0d6e65d495a30d098a06eb1ac7e63f1'
RELEASE_SHA256 = '51459b145f87e263ea4b77af3daf9e1bc41aaad7d77c6fd349fb554c98da4f9c'

def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--recovery-pack', type=Path, required=True)
    parser.add_argument('--cc', default='arm-none-eabi-gcc')
    parser.add_argument('--verify-release', action='store_true',
                        help='Reject output that differs from published 0.9.0')
    args = parser.parse_args()
    compiler = shutil.which(args.cc)
    if not compiler:
        parser.error('Install GNU Arm Embedded GCC 14.2.Rel1 or provide --cc')
    if not args.recovery_pack.is_file():
        parser.error('Recovery pack does not exist')
    if digest(args.recovery_pack) != PACK_SHA256:
        parser.error('Wrong recovery pack: expected SHA-256 ' + PACK_SHA256)
    work = ROOT / '.work'
    work.mkdir(exist_ok=True)
    # Never reuse objects, generated data, or executable scripts from the pack.
    with tempfile.TemporaryDirectory(prefix='recovered-', dir=work) as folder:
        stage = Path(folder)
        for name in ('src', 'tools', 'm1_native'):
            shutil.copytree(ROOT / name, stage / name,
                            ignore=shutil.ignore_patterns('__pycache__', '*.pyc'))
        shutil.copy2(ROOT / 'VERSION', stage / 'VERSION')
        with zipfile.ZipFile(args.recovery_pack) as archive:
            for entry in archive.infolist():
                parts = PurePosixPath(entry.filename).parts
                if len(parts) < 3 or parts[1] not in ('art', 'generated'):
                    continue
                if entry.is_dir():
                    continue
                if '..' in parts or PurePosixPath(entry.filename).is_absolute():
                    raise ValueError('Unsafe recovery path')
                if stat.S_ISLNK(entry.external_attr >> 16):
                    raise ValueError('Recovery symlinks are not supported')
                target = stage.joinpath(*parts[1:])
                target.parent.mkdir(parents=True, exist_ok=True)
                with archive.open(entry) as source, target.open('wb') as output:
                    shutil.copyfileobj(source, output)
        env = os.environ.copy()
        env.setdefault('NATIVE_EXTRA_CFLAGS', '-Wno-error=maybe-uninitialized')
        subprocess.run([sys.executable, str(stage / 'tools/build_native.py'),
                        '--cc', str(Path(compiler).resolve())],
                       cwd=stage, env=env, check=True)
        report = json.loads((stage / 'generated/native-build.json').read_text())
        rom = Path(report['rom'])
        result_hash = digest(rom)
        if args.verify_release and result_hash != RELEASE_SHA256:
            raise RuntimeError('Release mismatch: ' + result_hash)
        output_dir = ROOT / 'dist'
        output_dir.mkdir(exist_ok=True)
        output_rom = output_dir / rom.name
        shutil.copy2(rom, output_rom)
        report.update(rom=str(output_rom.resolve()),
                      recovery_pack_sha256=PACK_SHA256,
                      matches_release=result_hash == RELEASE_SHA256,
                      clean_compile=True,
                      original_rom_asset_regeneration=False)
        # Temporary ELF paths are not usable after cleanup.
        report.pop('elf', None)
        (output_dir / 'recovered-build.json').write_text(json.dumps(report, indent=2) + '\n')
        print('ROM:', output_rom)
        print('SHA-256:', result_hash)
        print('Matches published 0.9.0:', report['matches_release'])

if __name__ == '__main__':
    main()
