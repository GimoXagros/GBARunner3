# GBARunner3 Custom v0.2.3

This update keeps sound DMA running while a FLASH save waits for a previous ROM read. It also speeds up grass encounters in Pokémon Lazarus and Emerald Seaglass, and reduces repeated audio reads in Pokémon Unbound at High quality.

## Installation

Back up your NDS, saves, matching RTC files and settings. [Download GBARunner3-Custom.zip](https://github.com/GimoXagros/GBARunner3/releases/download/custom-v0.2.3/GBARunner3-Custom.zip) and verify its contents with `SHA256SUMS`. **Upgrading from v0.2.2 only requires replacing GBARunner3.nds.** All 304 supplied configurations are unchanged.

For a new installation, put the NDS in your launcher folder, copy the supplied configurations to `/_gba/configs/` on the SD card and supply your own BIOS at `/_gba/bios.bin`. Keep each save with its RTC sidecars. [Previous stable version](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.2)

## Comparison with v0.2.2

Thanks to @Teosas for the saves in [#38](https://github.com/GimoXagros/GBARunner3/issues/38) and [#39](https://github.com/GimoXagros/GBARunner3/issues/39). We replayed copies in an instrumented melonDS DS-mode build with matching inputs. Times below count DS frames. Hardware timing and listening checks are pending.

| Test | v0.2.2 | v0.2.3 |
| --- | ---: | ---: |
| Lazarus saves with a Direct Sound FIFO miss, 16 timings | 11 | 0 |
| Lazarus save write window, median | 533 | 534.5 |
| Acrisia City banner, normal exit / 3-frame delay | 205 / 250 | 190 / 190 |
| Lazarus grass transition, median of 6 encounters | 296 | 163.5 |
| Emerald Seaglass grass transition, 2 paired encounters | 82 / 82 | 73 / 72 |
| Unbound first Ace battle, English High, median of 10 | 438 | 281 |
| Unbound first Ace battle, Korean High, median of 2 | 442.5 | 291.5 |

### FLASH saves and sound

The first wait can run with interrupts masked before the save owns the storage transaction. GBARunner3 now services pending work-RAM sound requests during that wait. The change targets interruptions. Save speed varies with timing and storage.

In Lazarus we shifted the confirmation by 0–15 frames. We measured from the first to the last write and checked both FIFOs with 40 extra frames on either side. Miss counts went from 78 and 79 to zero on both channels. All 16 saves per build advanced from generation 7 to 8 with all 14 sections. Two fresh launches per build preserved the saved bytes.

Separate save and restart runs passed in Lazarus, Seaglass, and English and Korean Unbound. Their single write windows changed from 482 to 484, 181 to 175, 260 to 269 and 273 to 284 frames respectively. The Korean save retained its 16 trailing bytes. [Report and screenshots in #35](https://github.com/GimoXagros/GBARunner3/issues/35)

### City and grass effects

HBlank stays enabled. For verified handlers the emulator applies the original per-line scroll values, updates the register copies and acknowledges HBlank before dispatching a pending VBlank. Unknown callbacks use the guest handler. The grass measurement starts on the first observed effect callback and ends on entry to battle processing. Wild encounters vary. A third Seaglass route produced no encounter on v0.2.2 and was excluded.

### Unbound High audio

The VS animation itself took a median 217 versus 215 active frames in English. Most of the gain comes during battle initialization after the VS effect. The table measures from the first observed VS callback to the battle callback.

For the recognized mixer, DMA wraps inside three 448-byte slots per channel and keeps its position on late restarts. The mixer also has a shorter path for two signed ROM byte loads. Reading one slot behind the writer can add about one frame of sound latency. The High buffer change requires matching live DMA settings and buffer geometry.

In the 450 frames immediately after the VS callback ended, repeated nonzero 16-byte DMA1 reads fell from 28,050 to 28 across ten English runs and from 5,857 to zero across two Korean runs. Later turns still showed 337 and 226 repeats respectively. The game can miss a buffer write under load. Equal data can also be intentional. These counts do not measure audible glitches. The Korean Cloud Burst smoke test passed Ready and the countdown advanced.

[Paired screenshots and measurements](https://github.com/GimoXagros/GBARunner3/tree/custom-v0.2.3/docs/releases/evidence/v0.2.3) · [Build source](https://github.com/GimoXagros/GBARunner3/commit/d1bac7b1543363907cf193fd48431468521e893d)

NDS SHA-256 `46c4658435559243d4f662df8211b291893e999dc15c0c9451944370516cf818`
