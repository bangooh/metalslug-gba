# Third-party notices

## mslug-decompiled

Source: https://github.com/correo415415/mslug-decompiled

Pinned revision: `574a517547f05bc8c1539fab1b7d566035543496`.

Copyright (c) 2026 Metal Slug 1 decompilation contributors. The upstream MIT license is retained verbatim in `LICENSES/mslug-decompiled-MIT.txt`. The port refers to and adapts upstream reconstruction and build/conversion tools. Preserve the notice with covered material. This code license does not cover SNK game assets.

## Build dependencies

The audio extractor bundles **ymfm** (https://github.com/aaronsgiles/ymfm, BSD-3-Clause) and **z80** (https://github.com/superzazu/z80, MIT) under `tools/audio_renderer/third_party/`. Their original license files are retained beside the sources and in `LICENSES/`. These cores run only during local asset conversion, not on the GBA. They do not license the rendered soundtrack. The extraction wrapper is independently reconstructed; the unavailable upstream checkout is no longer a build dependency.

Python packages (Pillow, NumPy, SciPy, Capstone, Unicorn), the host toolchain, and the GNU Arm toolchain are installed separately under their own licenses. They are not bundled here.

## Original game and platform

Original Metal Slug game content and Neo Geo BIOS material remain subject to their respective rights holders' rights. Game Boy Advance belongs to Nintendo. No original game or BIOS download is provided and no endorsement is implied.

## GBA Wireless Adapter

The headers in [src/rfu](src/rfu) come from [gba-link-connection](https://github.com/afska/gba-link-connection/tree/e4095caec70e778c351542a48bc35c7d2d2f3a50/lib) by Rodrigo Alfonso. The [MIT license](src/rfu/LICENSE) is included.
