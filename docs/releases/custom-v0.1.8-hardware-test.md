# GBARunner3 Custom v0.1.8 hardware test candidate

This record describes the pattern-based v0.1.8 test build. The later
[v0.2.0 stable release](custom-v0.2.0.md) uses direct FLASH1M commands.

## Emerald Seaglass v3.0

On v0.1.7 the game read 0xFFFF when querying its FLASH1M V103 chip. It cleared the callback responsible for drawing the first screen, leaving the game viewport white. This driver has a different instruction sequence at three of the eight flash operations recognized in v0.1.7. The candidate recognizes either complete set of eight before installing the existing flash handlers. It uses the settings shipped with v0.1.7.

## Boot verification

The same unmodified 16 MiB Emerald Seaglass v3.0 ROM (CRC32 14465A33), GBA BIOS and clean save setup were used for the DS-mode comparison. The local melonDS interpreter includes ARM9 execution corrections. The candidate reached the title, and pressing A opened the New Game menu.

![Emerald Seaglass v3.0 title on the candidate](evidence/seaglass-v3/title.png)

![New Game menu after pressing A](evidence/seaglass-v3/new-game-menu.png)

Stock melonDS 1.1 in DSi mode loaded the ROM via HBMenu but stopped at a black screen after the GBARunner3 splash on both v0.1.7 and the candidate. The DSi and TWiLight Menu++ hardware report in issue #28 describes a white screen on v0.1.7. Candidate hardware verification is pending.

The linked regression suite passed 89 cases, including complete profiles, every missing operation, six mixtures of the two profiles and flash read/write behavior. The build uses devkitpro/devkitarm:20241104. The tested application is 227,840 bytes.

- Tested source with regression cases: f96a38b843af5644087e1c93daba73a04d29fa09
- Application SHA-256: 45fa66dd09a5e690f9fb7ffd043c60f130ec5034c346ecb9f0de2c3c8cdc6fa5
- [Pinned build and checks](https://github.com/GimoXagros/GBARunner3/actions/runs/46247330675)
- [Hardware report and discussion](https://github.com/GimoXagros/GBARunner3/issues/28)

## Hardware check before prerelease

Back up the current NDS and matching save and RTC files. Install the candidate NDS where the launcher expects it and merge the supplied configs into /_gba/configs. Keep your own BIOS at /_gba/bios.bin. Use a separately named ROM copy and a test save. Record the device, launcher version, first launch, title, New Game and whether normal saving followed by relaunching and selecting Continue restores the saved position. Restore the v0.1.7 NDS and your backup to roll back.

This candidate remained a hardware test. See the v0.2.0 release record for the subsequent hardware result on the direct FLASH1M build.
