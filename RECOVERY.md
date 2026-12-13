# 0.9.2 Recovery R1

This branch restores a source build from 9cbf5cf plus the Perf4 OBJ clear implementation. The complete Perf3 source tree could not be located. The recovery uses the project's Perf9 image as a behavioral reference. The menu, RGB5 response table, flash settings, scheduling, palette and collision optimizations were reconstructed. Historical implementation details, including later mission-specific changes, may differ.

## Build and verify

Follow [REBUILD.md](REBUILD.md) with your own original game and BIOS inputs. No earlier GBA image, binary patch, standalone converter or recovery archive is required. Use GNU Arm Embedded GCC 14.2.1. After generating assets, run the following from the repository root.

```sh
sh tests/run_recovery.sh
NATIVE_EXTRA_CFLAGS=-Wno-error=maybe-uninitialized python3 tools/build_native.py --cc arm-none-eabi-gcc
sha256sum dist/metal-slug-gba-native-v0.9.2.gba
```

A second checkout compiled all 288 units using the same regenerated assets. Both builds produced identical ROM bytes.

Reference output is 33,517,144 bytes. SHA-256 is `941982bd5962306fb347c77d0d109a36cf488e0ceb939cfae618a6c46c8f08ab`. The linker leaves 44 bytes of EWRAM and 16 bytes below the reserved IWRAM stack boundary. Recheck both when adding state. Use identical ROMs on both cable endpoints.

## Verification scope

The host suite checks auto fire, HUD, runtime input, option wrapping, compact link packets, checksum divergence, build mismatch and pixel edit recipes. Single-player menu defaults are manual fire, brightness 1 and LOW flash. A cable match initializes from the shared session configuration. L still toggles auto fire during play.

The mGBA 0.10.5 comparison used test-only tick-locked input and mission selection. For each mission and brightness, the 32-bit screen hashes for displayed frames 100 through 1200 matched Perf9. All 19,818 pairs matched. Eleven additional menu and transition samples matched, including a brightness adjustment, changing auto fire and selecting Tarma. On the recovered build the session confirmed player 2 and auto fire enabled. Timing below covers early gameplay only.

| Brightness | Perf9 FPS | Recovery R1 FPS |
|---|---:|---:|
| 1 | 29.515 | 29.499 |
| 3 | 29.440 | 29.427 |
| 5 | 29.438 | 29.427 |

The largest measured slowdown was M6 at brightness 3 and 5, from 28.968 to 28.803 FPS. The ROMs have different binary identities. This comparison does not establish equivalence in later M3/M6 collapses, full playthroughs, audio, physical cable sessions or on hardware.
