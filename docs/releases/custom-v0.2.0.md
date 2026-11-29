# GBARunner3 Custom v0.2.0

GBARunner3 now handles flash chip commands directly for games identified by the
`FLASH1M_V102` or `FLASH1M_V103` save tag. The game can run its own save
driver, even when recompilation changes its function signatures. Both 64 KiB
banks of the chip map to one ordinary 128 KiB `.sav` beside the ROM.

## Changes since v0.1.7

- Handle chip identification, bank selection, byte programming, sector erase
  and chip erase. Preserve changes to the 4 KiB sector buffer during writeback.
- Make changes to flash routines running from guest IWRAM visible to instruction
  fetch. Correct Thumb literal loads that cross the 2 MiB linear-ROM boundary.
  The latter fix restores Start-menu input in Pokémon Emerald Seaglass v3.0.
- Keep the DS RTC clock line high when switching the data direction between
  bytes so the game can read the console clock. A game can still set or reset
  its own cartridge clock. Seaglass issues a reset when registering a new game,
  which can make its first game clock read 12:00 AM.

## Verification

The maintainer ran the FLASH1M build on a physical Nintendo 2DS. Their Seaglass
v3.0 photographs show the title, Littleroot Town dialogue, a Torchic battle,
and the Start menu with SAVE selected and 10:01 PM displayed.
[Hardware reports and photographs](https://github.com/GimoXagros/GBARunner3/issues/28)

Separate DS-mode tests in a locally corrected melonDS core used a GBA BIOS.
Pokémon Lazarus v2.0 and Emerald Seaglass v3.0 booted with their flash routines
intact, saved in-game, and restored progress through Continue after a fresh
emulator launch. A full playthrough and stock melonDS 1.1 in DSi mode remain
outside this verification.

- Hardware-tested runtime source: `6114bf9e5bfaf7b74d210bfc6822e396e8dd97f5`.
- `GBARunner3.nds`: 229,888 bytes, SHA-256 `22bda2b79a8e9a2f2b55314ff786fdfab378c590684bd5fc2885c72581397c70`.
- [Pinned candidate build and regression results](https://github.com/GimoXagros/GBARunner3/actions/runs/46262292727)

## Features carried forward from earlier candidates

| Candidate | What carried forward |
| --- | --- |
| v0.1.0-rc1 | Cartridge GPIO RTC, correct invalidation of stale high-ROM cache metadata, and adjacent save files for ROM paths supplied by Pico Launcher. Later stable versions added persistent per-game RTC state. |
| v0.1.3-rc1 | Validation of patch-address arrays, linked JIT and cache tests, and pinned, reproducible builds. An invalid array preserves the previous settings for that property. |
| v0.1.3-rc2 | The display comparison and settings snapshot remain historical diagnostic evidence. The diagnostic executable was specific to that investigation. |
| v0.1.3-rc3 | ARM7 storage errors propagate through ARM9 and FatFs. Failed reads cannot publish a ROM cache block. Aligned save signatures can span logical 4 KiB boundaries across physically separate cache slots. |
| v0.1.8 hardware test | The Seaglass boot investigation established a second recompiled flash driver profile. v0.2.0 handles supported FLASH1M tags at the chip interface, covering the two games without matching those function profiles. |

## Installation and rollback

1. Back up the current NDS, your `.sav`, all matching `.g3rtc*` files and personal settings.
2. Download [GBARunner3-Custom.zip](https://github.com/GimoXagros/GBARunner3/releases/download/custom-v0.2.0/GBARunner3-Custom.zip).
   This is the same application for DS and DSi launchers.
3. Copy `GBARunner3.nds` to the location your launcher expects. Merge the
   supplied `_gba/configs` into `/_gba/configs` on the SD card. Use your own
   GBA BIOS at `/_gba/bios.bin`. Check the extracted files against `SHA256SUMS`.
4. Launch the GBA ROM through your usual frontend. Keep existing RTC sidecars
   with the matching save. For original v1 sidecars, consult the included
   `RTC-LEGACY-UPGRADE.md`. To roll back, restore v0.1.7 and your matching backups.
