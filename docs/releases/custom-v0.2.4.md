# GBARunner3 Custom v0.2.4

This release ships the BlocksDS application and targets music breakup during
the first Ace battle in Pokémon Unbound v2.1.1.1 at High quality.
[Download the ZIP](https://github.com/GimoXagros/GBARunner3/releases/download/custom-v0.2.4/GBARunner3-Custom.zip) · [Screenshots and data](https://github.com/GimoXagros/GBARunner3/tree/custom-v0.2.4/docs/releases/evidence/v0.2.4) · [Issue #39](https://github.com/GimoXagros/GBARunner3/issues/39)

## Updating

1. Back up your games' `.sav` and matching `.g3rtc*` files and your settings.
2. Replace `GBARunner3.nds` where your launcher expects it. Keep your launcher
   association and existing BIOS at `/_gba/bios.bin`.
3. For a new install, copy `_gba/configs` to `/_gba/configs` on the SD card.
   The 304 supplied defaults are unchanged from v0.2.3. Existing users can
   leave them in place. Preserve any custom settings.

The save and RTC formats are unchanged. No migration is needed for modern
RTC files. The bundled legacy guide and inspection tool apply to old
`.g3rtc` records. The ZIP contains no game, BIOS or save data.
Keep [v0.2.3](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.3)
and matching backups if you need to roll back.

## What changed

- ARM7 checks for an outstanding sound request before reading the FIFO
  position. This prevents duplicate refills during an ARM9 update.
- For the recognized Unbound mixer, each channel consumes a completed audio
  buffer once. An interrupt during mixing no longer changes the destination.
  If the game falls behind, playback fades to silence over 16 samples and
  resumes with fresh audio. High quality and HBlank remain enabled.
- The BlocksDS build also reduces work on resident sample reads, empty
  HBlank callbacks and FLASH1M byte programming. It keeps the existing
  storage checks and the libtwl hardware layer.

## What we measured

The figures below compare the released v0.2.3 NDS and the v0.2.4 NDS in
the same instrumented melonDS environment with matching inputs and copies
of the reporter's save. A stale read is a 16-byte transfer that reuses data
before the game has rewritten all 16 bytes. Counts combine channels A and B.

| DSi at 133 MHz, first 2,400 combat frames | Stale reads, v0.2.3 → v0.2.4 | Storage reads, v0.2.3 → v0.2.4 |
| --- | ---: | ---: |
| English, SD | 237 → 0 | 729 → 492 |
| English, DLDI | 143 → 0 | 691 → 572 |
| Korean, SD | 286 → 0 | 885 → 672 |

In DS mode the recorded combat windows had 616 → 0 stale reads across ten
English timings and 342 → 0 across two Korean timings. Median VS-to-combat
times were 279 → 281 and 289 → 288 frames respectively. Entry was slightly
slower in English. In two longer DS runs the first 300 frames of the return
to the field went from 458 to 0 stale reads in English and 576 to 0 in
Korean. We reloaded both v0.2.4 saves in new emulator processes.

Separate checks covered saves and reloads in Lazarus, Unbound and Emerald
Seaglass, the Lazarus city banner, grass encounters in Lazarus and Seaglass,
and the Korean Unbound Cloud Burst timer advancing past Ready.

## Remaining limits

There can still be short gaps when the game produces audio late. The English
DSi DLDI run needed about seven replacement bursts per channel in the first
2,400 combat frames. Field loading in DS mode required more. Turn outcomes
can differ even with matching inputs. These measurements do not establish
perfect sound on hardware. DSi field return and listening tests on physical
DSi and 2DS + DSpico remain open.

## Build identification

- Application source [0be0248](https://github.com/GimoXagros/GBARunner3/commit/0be0248ac78556514b41601a90e0387d20945b7b)
- [BlocksDS build instructions](https://github.com/GimoXagros/GBARunner3/blob/custom-v0.2.4/docs/blocksds.md)
- `GBARunner3.nds` size 235,520 bytes
- NDS SHA-256 `17e41417a2f4e1472f065b5c7ccf2b070dcee77331503c6140f67aeaa90b6f2e`

The NDS matches the Ace39 Phase test binary. The release script pins the
application source and binary, verifies the banner and config manifest,
and packages the files listed in `SHA256SUMS`. The public release workflow
repackages the attached NDS against the tag and compares the entire ZIP.
The separate devkitARM nightly artifact is a different build.
