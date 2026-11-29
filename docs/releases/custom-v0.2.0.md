# GBARunner3 Custom v0.2.0

## Changes since v0.1.7

- **FLASH1M saves.** Games tagged `FLASH1M_V102` or `FLASH1M_V103` can run their own save drivers even when recompilation changes the driver’s function signatures. GBARunner3 handles chip identification, bank selection, programming and erasure directly. It writes changes from both 64 KiB banks to a single 128 KiB `.sav` beside the ROM and executes updated flash routines in guest RAM.
- **Seaglass Start menu.** A fix for Thumb literal reads across the 2 MiB ROM boundary lets the player move the cursor after opening the menu in Pokémon Emerald Seaglass v3.0.
- **Console clock.** GBARunner3 now holds the DS clock line high when changing data direction between bytes during an RTC read. Seaglass resets its cartridge clock when registering a new game, so its first in-game time can still be 12:00 AM.

## Nintendo 2DS hardware test

The maintainer reached the **Emerald Seaglass v3.0** title screen, spoke to a character in Littleroot Town, battled Zigzagoon with Torchic, and moved the Start-menu cursor to **SAVE**. The menu displayed **10:01 PM**. [Four photographs from the Nintendo 2DS test](https://github.com/GimoXagros/GBARunner3/issues/28#issuecomment-7256538731)

## Save and Continue test in melonDS

In DS mode with a GBA BIOS, **Emerald Seaglass v3.0** and **Pokémon Lazarus v2.0** each created a 128 KiB save using the game’s original flash driver. After a fresh emulator launch, selecting **Continue** restored progress in both games. This test used a locally corrected melonDS core. A full playthrough and stock melonDS 1.1 in DSi mode remain unverified.

## Install or roll back

1. Back up your current NDS, `.sav`, matching `.g3rtc*` files and personal settings.
2. Download the [v0.2.0 ZIP](https://github.com/GimoXagros/GBARunner3/releases/download/custom-v0.2.0/GBARunner3-Custom.zip). DS and DSi launchers use the same `GBARunner3.nds`. Copy it to the folder your launcher expects.
3. Merge the supplied configuration files into `/_gba/configs/` on the SD card, keeping your personal settings. Supply your own GBA BIOS at `/_gba/bios.bin`. The archive includes per-file checksums in `SHA256SUMS`.
4. Launch the ROM through your usual frontend. Keep RTC sidecars with their matching save. For original v1 sidecars, see the included `RTC-LEGACY-UPGRADE.md`. To roll back, restore v0.1.7 and its matching backups.

For future stable updates, use the [latest stable ZIP](https://github.com/GimoXagros/GBARunner3/releases/latest/download/GBARunner3-Custom.zip).

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `GBARunner3-Custom.zip` | 399,277 | `47251d418439765ace32d080c33151275aae54c2e11d09ffab86c04534f47688` |
| `GBARunner3.nds` (tested on Nintendo 2DS) | 229,888 | `22bda2b79a8e9a2f2b55314ff786fdfab378c590684bd5fc2885c72581397c70` |

[Hardware-tested build at `6114bf9`](https://github.com/GimoXagros/GBARunner3/actions/runs/46262292727) · [Release PR #34](https://github.com/GimoXagros/GBARunner3/pull/34) · [Tagged release build](https://github.com/GimoXagros/GBARunner3/actions/runs/46267438369)

## Earlier release notes

| Candidate history | Stable release notes |
| --- | --- |
| v0.1.0-rc1 and v0.1.0-rc5 | [v0.1.1 updates](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.1) |
| v0.1.3-rc1, v0.1.3-rc2 and v0.1.3-rc3 | [v0.1.4 updates](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.4) |
