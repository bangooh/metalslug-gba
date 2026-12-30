# Metal Slug GBA 0.9.5 — local ROM builder

[**v0.9.5 release notes**](docs/releases/0.9.5.md) — Keep holding Left or Right to throw grenades while walking. This update reduces co-op synchronization overhead and speeds up sprite processing in crowded scenes, including the Mission 6 bridge.

Use **v0.9.5 on both systems**. Connect the cable or Wireless Adapters before powering on. Start a mission on one system and wait at the title on the other. After about five seconds of lost communication, the host continues solo and the guest can rejoin. Physical link testing is pending.

OPTION → DIFFICULTY selects LEVEL 1–8 with Left/Right or A. The default and demo are LEVEL 4. The host sets the linked game level. Auto fire takes priority over the level in the HUD.

Choose 1P START for Marco or 2P START for Tarma. OPTION also changes auto fire, brightness (1–5) and screen flash (OFF, LOW, FULL). These three settings default to OFF, 1 and LOW. See [recovery notes](RECOVERY.md).

[![Metal Slug GBA showcase — watch on YouTube](https://i.ytimg.com/vi/mw27wIs_3OQ/hqdefault.jpg)](https://youtu.be/mw27wIs_3OQ)

Unofficial native Game Boy Advance fan port by **Bangoo**. This repository contains source code, conversion tools, and ROM-relative pixel edit recipes. Supply your own original game and Neo Geo BIOS files to extract, convert, apply the graphics edits, and build the GBA cartridge locally.

[한국어 안내](README.ko.md) · [Build details](REBUILD.md) · [Asset provenance](ASSET_PROVENANCE.md) · [Copyright](NOTICE.md)

No original game ROM, BIOS, complete extracted artwork, music, or compiled GBA ROM is distributed here. Reconstructed editor files and build products remain on your computer. This publication uses a new history; older development snapshots are not part of it.

## Build from the two original ZIPs

A fresh checkout plus **`mslug.zip` and `neogeo.zip`** is sufficient once the
compiler and Python dependencies below are installed. The builder no longer
clones or downloads `correo415415/mslug-decompiled`. No recovery asset archive,
previous `.gba`, or private source checkout is required.

Graphics and game catalogs are extracted directly from the input ROMs. The
sound extractor now executes the original M1/V ROMs using bundled Z80/YMFM
cores. **Its audio differs from the historical 0.9.0 release, so the resulting
ROM has a different SHA-256.** Historical capture lengths and loop positions
are retained as conversion settings. Use the same newly built ROM on both
consoles for link play. See [REBUILD.md](REBUILD.md) for verification scope and
the optional exact historical recovery route.

## Required files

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

## Build

Validated on Linux x86-64 with Python 3.12, host GCC/G++, Git, and **GNU Arm Embedded GCC 14.2.Rel1 (C/C++17)**. Install these tools first. Other compiler versions and native Windows/macOS builds have not been validated; Windows users can use a Linux environment such as WSL.

```sh
python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install -r requirements.txt
python3 build_rom.py --rom /path/to/mslug.zip --bios /path/to/neogeo.zip --cc /path/to/arm-none-eabi-gcc
```

The builder checks the original input hashes before conversion. Required ZIP member names, sizes, and SHA-256 values are in [assets/input-hashes.json](assets/input-hashes.json). No download source for copyrighted game or BIOS files is provided. Use files you are entitled to use under the rules that apply to you.

After installing dependencies, conversion and compilation run without network downloads. Allow several GB of disk space and several minutes. `.work/input` stages your local ROM members and the bundled decoders; it is not an external checkout.

Output: `dist/metal-slug-gba-native-v0.9.5.gba`

## Verification

Host tests used temporary data for menu, HUD and link checks. The ROM builds with the ARM C++17 frontend installed alongside GCC. Wireless Adapter hardware testing is pending. Use the same build on both consoles for link play. The [standalone build audit](audit/standalone-build.json) covers 0.9.0 only.

## Rights and credits

Metal Slug and its original game content belong to their respective rights holders, including SNK. Game Boy Advance is a Nintendo trademark. This is an unofficial project with no endorsement or affiliation.

Thanks to the **mslug-decompiled contributors** for the upstream reconstruction and tools. Its MIT notice is retained in [LICENSES/mslug-decompiled-MIT.txt](LICENSES/mslug-decompiled-MIT.txt). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for scope and dependencies. No blanket open-source license has been selected for Bangoo's separate original contributions. An upstream code license does not license original game assets, and requiring original input files does not establish legal clearance for every part of a fan port.

## Reports and contributions

Report the source revision, ROM hash, device/emulator, flash cartridge, mission, and reproduction steps. Do not attach ROMs, BIOS files, extracted graphics/audio, generated editor projects, or compiled game cartridges to public issues or releases. Keep `art/`, `generated/`, `build/`, and `dist/` local. See [REBUILD.md](REBUILD.md) for checks.
