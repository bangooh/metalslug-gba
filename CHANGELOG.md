# Changelog

## 0.9.0

### Standalone build restoration

- Remove the unavailable decompilation checkout from the required build path.
- Extract symbolic catalogs and graphics from validated user-supplied ROMs.
- Bundle licensed Z80/YMFM cores and reconstruct the offline sound renderer.
- Retain historical audio capture windows while generating all samples anew;
  this changes audio bytes, the ROM SHA-256 and link build identity.
- Keep the optional recovery-pack route for exact historical release output.

### Original public release

- Establish the public release version as 0.9.0.
- Build locally from user-supplied original game and BIOS ZIP files.
- Preserve edited graphics through verified ROM-relative pixel recipes.
- Include English/Korean build instructions and copyright/third-party notices.
- Keep original ROMs, BIOS files, reconstructed art/audio, and compiled cartridges out of the public repository.

Version 0.9.0 includes the native GBA gameplay code and the local asset reconstruction pipeline. Both linked consoles must run the same 0.9.0 build. Build and reconstruction checks passed; no new hardware gameplay test was performed for this release.
