# Changelog

## [0.9.5](docs/releases/0.9.5.md)

- Keep walking left or right when throwing a grenade with the same direction held.
- Compress game state for drop-in co-op, skip redundant cable exchanges and acknowledge wireless data earlier.
- Optimize Mission 6 bridge scaling, dense sprite placement, palette and terrain updates, collision checks and explosion debris.
- Add tests for game state compression and malformed synchronization data.

## [0.9.4.1](docs/releases/0.9.4.1.md)

- Detect Wireless Adapters automatically and allow guests to join a mission in progress.
- Recover from short interruptions on cable or wireless. After about five seconds without progress, keep the host playing and return the guest to the title for re-entry.

## [0.9.4](docs/releases/0.9.4.md)

- Add experimental two-player GBA Wireless Adapter support from the title screen.
- Highlight controls in the tutorial and optimize effects, background processing, sprite allocation and audio.

## [0.9.3](docs/releases/0.9.3.md)

- Add eight difficulty levels for Marco and Tarma. Keep LEVEL 4 as the default and for demos.
- Synchronize difficulty with the link host and display the level when auto fire is off.

## 0.9.2 Recovery R1 (test build)

- Restore Marco, Tarma and OPTION entries on the title screen.
- Add brightness levels 1–5 and screen flash options OFF, LOW (default) and FULL.
- Restore rendering and entity optimizations from the Perf series. See [verification scope](RECOVERY.md).
- Normalize checksums on compact link frames and fingerprint campaign headers.
- Keep standalone GUI converter files outside this branch.

- L toggles auto fire independently for each player. While enabled, hold B
  to keep firing within the existing weapon animation and projectile limits.
- Show "Auto fire" in that player's former bottom credit area while enabled;
  clear it when disabled. A remains jump and R remains grenade.
- Auto-fire settings are included in link snapshots and desync checks. Both
  consoles must use the same updated build.

## 0.9.1

- Performance: rewritten audio mixer common path; ARM hot code moved out of ROM
  (IWRAM/Thumb); source-tracked incremental background plan; incremental sprite
  tile compaction; sticky object retry tier (M6 boss sail collapse runs about
  60% faster in game progress). Simulation is unchanged in deterministic A/B runs.
- Fix: world-locked 75% sprite rounding, so world-fixed objects no longer drift
  1 px against the ground.
- Fix: layers that scroll at the ground's rate are placed by their whole
  source-pixel offset from the ground (M2 boss waterfall shake, 1 px backdrop
  column beside the M1 boss).
- Controls: A jumps and B fires (R grenade unchanged). HOW TO PLAY, tutorial
  captions and tutorial button lights follow the new layout.
- Title screen shows "V 0.9.1" in the lower-left corner.
- Optional `-DNATIVE_WAITCNT=0x431B` (WS0 2/1) build for carts and emulators
  that support it; the default keeps the original 0x4317.
- Link play requires both consoles to run the same 0.9.1 build. No hardware
  test was performed for this release.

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
