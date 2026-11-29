# Metal Slug GBA 0.9.0 — local ROM builder

[![Metal Slug GBA showcase — watch on YouTube](https://i.ytimg.com/vi/mw27wIs_3OQ/hqdefault.jpg)](https://youtu.be/mw27wIs_3OQ)

Unofficial native Game Boy Advance fan port by **Bangoo**. This repository contains source code, conversion tools, and ROM-relative pixel edit recipes. Supply your own original game and Neo Geo BIOS files to extract, convert, apply the graphics edits, and build the GBA cartridge locally.

[한국어 안내](README.ko.md) · [Build details](REBUILD.md) · [Asset provenance](ASSET_PROVENANCE.md) · [Copyright](NOTICE.md)

No original game ROM, BIOS, complete extracted artwork, music, or compiled GBA ROM is distributed here. Reconstructed editor files and build products remain on your computer. This publication uses a new history; older development snapshots are not part of it.

## Current build status and recovered clean build

The original-ROM extraction route below depends on `correo415415/mslug-decompiled`
commit `574a517547f05bc8c1539fab1b7d566035543496`. That repository currently returns
404. A fresh clone plus `mslug.zip` and `neogeo.zip` is therefore **not sufficient**
for that route. It still works only if the required upstream checkout is available.

The supported recovery route clean-compiles this repository's code with a
separately supplied, locally held **MetalSlug-GBA-0.9.0-Offline-Source.zip**.
The corrected pack must have SHA-256 `5659414a7b61915fa047e9cb787e2095f0d6e65d495a30d098a06eb1ac7e63f1`.
The pack contains recovered game assets and is not distributed in this public
repository. Without that pack or the original upstream checkout, a complete build
is not currently available. This is a clean compilation from recovered assets,
not a restoration of the original-ROM extraction pipeline.

Install Python 3.12, Pillow, numpy, and GNU Arm Embedded GCC 14.2.Rel1 first:

```sh
python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install Pillow numpy
python3 build_recovered.py \
  --recovery-pack /path/to/MetalSlug-GBA-0.9.0-Offline-Source.zip \
  --cc /path/to/arm-none-eabi-gcc \
  --verify-release
```

Every run uses a new temporary directory and compiles all 288 units without
reusing object files. Only `art/` and `generated/` are imported from the pack;
compiler tools and gameplay sources come from this checkout. No upstream download
occurs. Output: `dist/metal-slug-gba-native-v0.9.0.gba`, with a build report at
`dist/recovered-build.json`. Omit `--verify-release` when intentionally modifying
the game; the flag requires byte-identical release output.

See [REBUILD.md](REBUILD.md) for recovery scope and the guarded link-identity rule.

## Original-ROM route: required files

Prepare two ZIP archives: **`mslug.zip` (Metal Slug 1 / Neo Geo)** and **`neogeo.zip` (Neo Geo BIOS)**. Pass their local paths to `--rom` and `--bios`. They are not included in this repository.

ZIP file size, compression level, entry order, and timestamps can differ. Compatibility is determined from the required **decompressed members**, not the hash or size of the whole ZIP. The tables below list CRC32 values for identification; the builder verifies each required member's exact filename, size, and **SHA-256** against [assets/input-hashes.json](assets/input-hashes.json).

### Game archive: `mslug.zip`

These nine files match the standard Metal Slug - Super Vehicle-001 game ROM set.

| Required ZIP member | Size (bytes) | CRC32 |
|---|---:|---|
| `201-p1.bin` | 2,097,152 | `08d8daa5` |
| `201-m1.bin` | 131,072 | `c28b3253` |
| `201-v1.bin` | 4,194,304 | `23d22ed1` |
| `201-v2.bin` | 4,194,304 | `472cf9db` |
| `201-s1.bin` | 131,072 | `2f55958d` |
| `201-c1.bin` | 4,194,304 | `72813676` |
| `201-c2.bin` | 4,194,304 | `96f62574` |
| `201-c3.bin` | 4,194,304 | `5121456a` |
| `201-c4.bin` | 4,194,304 | `f4ad59a3` |

The repository builder currently requires the `.bin` names above, including case. If your matching ROMs use MAME names such as `201-p1.p1` or `201-c1.c1`, rename the corresponding members to `201-p1.bin` or `201-c1.bin` before repacking. Renaming does not change the required ROM contents or hashes. Each required basename must occur exactly once.

### BIOS archive: `neogeo.zip`

| Required ZIP member | Size (bytes) | CRC32 |
|---|---:|---|
| `sfix.sfix` | 131,072 | `c2ea0cfd` |
| `000-lo.lo` | 131,072 | `5a86cff2` |
| `neo-epo.bin` | 131,072 | `d27a71f1` |

Place these BIOS members at the ZIP root, not inside a subfolder. A BIOS archive containing only another regional BIOS or UniBIOS is insufficient: this build requires the specific members and SHA-256 values listed above and in the manifest. Additional unrelated members are allowed.

## Original-ROM build (requires the missing upstream checkout)

Validated on Linux x86-64 with Python 3.12, host GCC/G++, Git, and **GNU Arm Embedded GCC 14.2.Rel1**. Install these tools first. Other compiler versions and native Windows/macOS builds have not been validated; Windows users can use a Linux environment such as WSL.

```sh
python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install -r requirements.txt
python3 build_rom.py --rom /path/to/mslug.zip --bios /path/to/neogeo.zip --cc /path/to/arm-none-eabi-gcc
```

The builder checks the original input hashes before conversion. Required ZIP member names, sizes, and SHA-256 values are in [assets/input-hashes.json](assets/input-hashes.json). No download source for copyrighted game or BIOS files is provided. Use files you are entitled to use under the rules that apply to you.

The first run downloads the pinned [mslug-decompiled](https://github.com/correo415415/mslug-decompiled) source checkout. Allow several GB of disk space and several minutes for conversion and compilation. Use `--source /path/to/checkout` to supply that exact upstream revision yourself.

Output: `dist/metal-slug-gba-native-v0.9.0.gba`

## Verification

The verified **0.9.0** build produces: **33,518,376 bytes**; SHA-256 `51459b145f87e263ea4b77af3daf9e1bc41aaad7d77c6fd349fb554c98da4f9c`.

Release version: **0.9.0**. Build and asset reconstruction checks passed. Both linked consoles must use the same 0.9.0 build. Compilation is not a new hardware or gameplay test.

## Rights and credits

Metal Slug and its original game content belong to their respective rights holders, including SNK. Game Boy Advance is a Nintendo trademark. This is an unofficial project with no endorsement or affiliation.

Thanks to the **mslug-decompiled contributors** for the upstream reconstruction and tools. Its MIT notice is retained in [LICENSES/mslug-decompiled-MIT.txt](LICENSES/mslug-decompiled-MIT.txt). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for scope and dependencies. No blanket open-source license has been selected for Bangoo's separate original contributions. An upstream code license does not license original game assets, and requiring original input files does not establish legal clearance for every part of a fan port.

## Reports and contributions

Report the source revision, ROM hash, device/emulator, flash cartridge, mission, and reproduction steps. Do not attach ROMs, BIOS files, extracted graphics/audio, generated editor projects, or compiled game cartridges to public issues or releases. Keep `art/`, `generated/`, `build/`, and `dist/` local. See [REBUILD.md](REBUILD.md) for checks.
