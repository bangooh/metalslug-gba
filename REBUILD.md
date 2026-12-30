# Rebuilding Metal Slug GBA 0.9.4.1

## Standalone original-ROM build

Required project inputs are this repository, `mslug.zip`, and `neogeo.zip`.
There is no upstream checkout, recovery pack, previous GBA cartridge, or asset
download in this route. See README.md for required ZIP members and hashes.

Tested environment: Linux x86-64, Python 3.12, host GCC/G++, GNU Arm Embedded
GCC 14.2.Rel1. Install `requirements.txt` before building. Native Windows/macOS
builds are not validated; Windows users can use WSL.

```sh
python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install -r requirements.txt
python3 build_rom.py --rom /path/to/mslug.zip --bios /path/to/neogeo.zip \
  --cc /path/to/arm-none-eabi-gcc
```

After dependencies are installed, conversion and compilation need no network.
Output: `dist/metal-slug-gba-native-v0.9.4.1.gba`.
Build report: `generated/native-build.json`.
Allow several GB of disk space and several minutes.

## Extraction pipeline

1. Validate original members by size and SHA-256.
2. Normalize P-ROM bytes and stage inputs under `.work/input`.
3. Extract game tables directly from P-ROM, using address/name metadata in
   `assets/source-symbols.json`. No decompiled ASM/C checkout is required.
4. Decode original C/S graphics using `tools/neogeo_extract`, restore ROM-relative
   pixel edits, and rebuild drawing, background, font and presentation data.
5. Execute the original M1 sound driver with bundled Z80/YMFM cores and V-ROM
   samples. Convert stereo output to 6000 Hz mono IMA and selected PCM caches.
6. Compile all native game sources and link the cartridge.

`assets/upstream-reference-hashes.json` preserves historical provenance hashes
used by content-guarded release overrides. They are NOT hashes of files fetched
or validated by the current build. Actual input ROM hashes are checked separately.

## Audio and historical release distinction

The unavailable historical sound renderer was independently reconstructed.
The new audio is generated from original M1/V files; no historical audio blob is
embedded in the repository. Its samples differ from the historical release.
`assets/audio-capture-windows.json` preserves the historical capture lengths and
loop offsets as explicit conversion settings, not newly detected natural endings.
Track/stop tables are read from M1, and replies are captured during execution.

The standalone ROM therefore is **not byte-identical to the old release**. Its
new fingerprint deliberately prevents treating changed inputs as the original
link build. Use the same ROM on both linked consoles. Physical link, full mission
playthrough and listening tests remain outside this build verification.

See `audit/standalone-build.json` for the historical 0.9.0 output hash, checks and
limitations. This report distinguishes extraction/compilation from gameplay tests.

## Optional historical recovery route

`build_recovered.py` remains available for owners of the corrected private
`MetalSlug-GBA-0.9.0-Offline-Source.zip` with SHA-256
`5659414a7b61915fa047e9cb787e2095f0d6e65d495a30d098a06eb1ac7e63f1`.
It is NOT required by `build_rom.py`, and the pack is not publicly distributed.

```sh
python3 build_recovered.py --recovery-pack /path/to/MetalSlug-GBA-0.9.0-Offline-Source.zip \
  --cc /path/to/arm-none-eabi-gcc --verify-release
```

This optional route clean-compiles recovered assets and reproduces the historical
33,518,376-byte ROM with SHA-256
`51459b145f87e263ea4b77af3daf9e1bc41aaad7d77c6fd349fb554c98da4f9c`.
The guarded original link identity in `tools/build_fingerprint.py` applies only
to the exact audited historical input digest. Other inputs receive new identities.

## Local checks and publication scope

```sh
python3 -m unittest discover -s tests -v
```

These synthetic tests verify pixel recipe validation, not a full ROM build.
For a clean build use a fresh clone, not an old `generated/` directory.
`art/`, `generated/`, `build/`, `dist/`, and `.work/` stay local and are ignored.
Do not force-add them or upload original inputs/output ROMs to public releases.
