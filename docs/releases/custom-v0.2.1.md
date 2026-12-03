# GBARunner3 Custom v0.2.1

The maintainer confirmed on a **Nintendo 2DS with DSpico** that the reported save slowdown and audio problem is resolved and that Pokémon Unbound's **Cloud Burst** progresses past Ready. [Hardware report](https://github.com/GimoXagros/GBARunner3/issues/35#issuecomment-7387548248)

## Changes since v0.2.0

- **Saving and background music.** FLASH1M tracks changes in 512-byte blocks and combines adjacent writes. Repeated flash polling and programming can use the resident save cache directly. The storage wait loop now services pending sound DMA requests from guest work RAM, so ARM7 can keep playing while ARM9 waits for the SD card. [Save implementation and tests](https://github.com/GimoXagros/GBARunner3/pull/36)
- **Cloud Burst.** On recognized Pokémon Unbound v2.1.1.1 English and Korean ROMs, the loader moves the scanline callback and its division call into resident memory at startup. The HBlank interrupt still drives the original ground perspective calculation. The ROM file on the card stays intact.
- **Emerald Expansion startup.** GBARunner3 recognizes the relocated Emerald startup instructions in supported RHHEXP builds and respects custom JIT settings. This change adapts SeppNel's [upstream contribution](https://github.com/Gericom/GBARunner3/pull/213).

## Emulator results

Each pair used the same ROM, seed save and button sequence in a locally instrumented melonDS DS-mode build. The comparison starts from the previous Cloud Burst test build (`c867bee`). Frames run from the last save confirmation to the first capture showing the complete save message, sampled every eight DS frames.

| Game | DS frames before → after | FIFO misses per active channel before → after |
| --- | ---: | ---: |
| Emerald Seaglass v3.0 | 248 → 240 | 20 → 0 |
| Lazarus v2.0 | 576 → 552 | 43 → 0 |
| Unbound v2.1.1.1 English | 368 → 328 | 538 → 0 |
| Unbound v2.1.1.1 Korean | 363 → 315 | 531 → 0 |

All four runs restored the new progress through Continue in a fresh process. In both Unbound versions Cloud Burst ran through its countdown and returned to the casino. The hardware report above covers playability and saving. Timing and FIFO counts in the table were measured in the emulator.

## Installation

1. Back up your current NDS, saves, matching RTC sidecars and personal settings.
2. Download [GBARunner3-Custom.zip](https://github.com/GimoXagros/GBARunner3/releases/download/custom-v0.2.1/GBARunner3-Custom.zip). Copy `GBARunner3.nds` to the location your launcher uses.
3. On a new installation, copy `_gba/configs/` to the same path on the SD root and supply your GBA BIOS at `/_gba/bios.bin`. If updating from v0.2.0, the 304 supplied configs are identical. Keep your installed configurations and personal changes.
4. Keep each `.sav` and its RTC sidecars together. The package includes the legacy RTC migration guide, inspection tool and per-file checksums in `SHA256SUMS`. [Previous stable release](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.0)

The hardware-tested [source commit](https://github.com/GimoXagros/GBARunner3/commit/2eb05948231de7a36ae6f42ef0a6d4f43214b618) produced a 232,960-byte NDS with SHA-256 `6582803ec223f71573989ce9a8d15c0277d88d467e253c968ad9be12a3752b67`. The release packager verifies this digest before assembling the archive.
