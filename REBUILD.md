# Rebuilding Metal Slug GBA 0.9.0

## Supported recovery build

Run `build_recovered.py` as shown in README.md. The separately supplied corrected
recovery ZIP is required and checked by SHA-256 before extraction. It is not
included or publicly hosted here. Python 3.12, Pillow, numpy, and GNU Arm Embedded
GCC 14.2.Rel1 are required. Once installed, compilation needs no network access.

This entry point stages only the pack's art and generated assets in a new
`.work/recovered-*` directory, copies source and tools from the current checkout,
and compiles every unit without an object cache. Temporary files are cleaned up;
the ROM and report remain in `dist/`. No prebuilt ROM is copied from the pack.
The validated output is 33,518,376 bytes with SHA-256
`51459b145f87e263ea4b77af3daf9e1bc41aaad7d77c6fd349fb554c98da4f9c`.

The recovery repaired drawing tables and recomputed palette-usage masks. All
output bytes except the 16-byte link identity were compared with the supplied
original release before restoring that identity. `tools/build_fingerprint.py`
restores it only for the exact audited input digest; changed source/header/asset
inputs use their freshly computed identity. No output-ROM patch is applied.
This does not recover the upstream decompilation or all original-ROM converters.

## Original-ROM extraction route (currently blocked without an upstream backup)

`build_rom.py` requires upstream commit
`574a517547f05bc8c1539fab1b7d566035543496`. The upstream repository currently
returns 404. The historical pipeline below is documented for users who retained
that checkout, not as a working download route. The public repository alone is
not a self-contained asset bundle.

## Inputs and dependencies

- Game and BIOS ZIP files matching `assets/input-hashes.json`. Exact required members are checked for size and SHA-256; ambiguous duplicate members are rejected. BIOS members must be at the ZIP root.
- Python dependencies in `requirements.txt`.
- Git and host C/C++ compilers for source utilities and audio rendering.
- GNU Arm Embedded GCC 14.2.Rel1 (tested). Pass its `arm-none-eabi-gcc` executable via `--cc`, or put it in PATH.
- Upstream `correo415415/mslug-decompiled` revision `574a517547f05bc8c1539fab1b7d566035543496`. The wrapper fetches it into `.work/upstream`, or checks the revision of the supplied `--source` checkout. An existing checkout at another revision is rejected.

## Pipeline

1. Validate original ZIP members before creating asset outputs.
2. Import source catalogs, original tiles, FIX graphics, maps, and palettes from the supplied game ROM.
3. Reconstruct the local editor inputs from `assets/index.json`. Every image checks the ROM-derived base hash, applies the indexed changed pixels, and checks the resulting hash. JSON editor files also check their exact reconstructed byte hash.
4. Apply the existing font, character, HUD, background, and presentation conversion stages. Audio is rendered from the supplied original files locally.
5. Compile and link the native GBA program. Read `generated/native-build.json` for the resulting size and hash.

`art/`, `generated/`, `build/`, `dist/`, validation images, and `.work/` are local build products and are ignored by Git. Keep ROM/BIOS inputs outside the repository. Ignoring files is only a guardrail: do not use `git add -f` on these outputs.

## Checks without original inputs

```sh
python3 -m unittest discover -s tests -v
```

These synthetic tests check patch application and rejection of incorrect source/result hashes and invalid edit positions. They do not require or include original artwork. A full cartridge build requires either the recovery pack and compiler, or the original inputs, upstream checkout and full conversion dependencies.

## Reproducibility

The verified **0.9.0** build produces a 33,518,376-byte ROM. SHA-256: `51459b145f87e263ea4b77af3daf9e1bc41aaad7d77c6fd349fb554c98da4f9c`.

Output: `dist/metal-slug-gba-native-v0.9.0.gba`.

Original asset reconstruction was verified when the upstream checkout was available. The recovery route is separately verified by a fresh 288-unit compilation and exact release hash comparison. The embedded link compatibility fingerprint includes the version; both linked consoles must run the same 0.9.0 build.

These checks do not establish full game correctness, performance, compatibility with other inputs/toolchains, or legal clearance. No new hardware gameplay test was performed for this release. No automatic CI workflow uploads ROMs or assets.
