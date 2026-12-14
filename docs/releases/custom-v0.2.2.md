# GBARunner3 Custom v0.2.2

Thanks to @Teosas for the two saves attached to [#35](https://github.com/GimoXagros/GBARunner3/issues/35)'s follow-up reports. They let us test saving and two slow screen transitions independently.

- **FLASH saves** — When interrupts are masked, GBARunner3 services pending sound DMA requests from guest work RAM before flushing the write buffer. It continues to service requests while waiting for storage.

- **Pokémon Lazarus v2.0** — Movement responds sooner while the Acrisia City name banner slides away after leaving the lab. [Issue #38](https://github.com/GimoXagros/GBARunner3/issues/38)
- **Pokémon Unbound v2.1.1.1** — The first battle with Ace gets through the versus animation faster, especially at High audio quality. [Issue #39](https://github.com/GimoXagros/GBARunner3/issues/39)

HBlank stays enabled. For two recognized callbacks, GBARunner3 updates the background scroll register and interrupt flags directly. It checks the ROM code, active interrupt handler and live callback before taking this path. Other callbacks and competing interrupts use the usual guest dispatcher.

## Tests with the attached saves

We replayed each save with matching inputs on v0.2.1 and v0.2.2 in an instrumented melonDS DS-mode build. Each number counts DS frames where the relevant callback was registered at the end of the frame. These counts measure the effect's duration on that route. Actual console timing depends on the setup.

| Effect | v0.2.1 | v0.2.2 |
| --- | ---: | ---: |
| Lazarus city banner | 520 | 205 |
| Unbound Ace intro, Low | 192 | 180 |
| Unbound Ace intro, Medium (save default) | 306 | 181 |
| Unbound Ace intro, High | 1,166 | 221 |

The Lazarus player walked away from the building. In the English Unbound save, the battle reached move selection and the first turn. Both versions recorded zero Direct Sound FIFO misses during the measured transitions. The reported crackle still needs a listening check on hardware. The English and Korean Cloud Burst regression runs completed a round and returned to the casino.

## Saving and restarting

We saved on copies of both attachments and loaded them in fresh emulator processes. The latest complete save generation advanced from 7 to 8 in Lazarus and from 9 to 10 in Unbound. From the first to the last write, the new runs took 519 and 230 DS frames respectively (531 and 231 on v0.2.1). Both versions recorded zero FIFO misses during those writes. These intervals exclude the confirmation screens.

The separate v0.2.1 regression routes for Seaglass, Lazarus and both English and Korean Unbound also passed save and reload checks. Hardware retesting of this release is pending.

## Updating

Back up your NDS, saves, matching RTC sidecars and personal settings. Download [GBARunner3-Custom.zip](https://github.com/GimoXagros/GBARunner3/releases/download/custom-v0.2.2/GBARunner3-Custom.zip). From v0.2.1, replace only `GBARunner3.nds` in your launcher's folder. The 304 supplied configurations are identical.

For a new installation, copy the included `_gba/configs/` directory to `/_gba/configs/` on the SD card and supply your GBA BIOS at `/_gba/bios.bin`. Keep each save and its RTC sidecars together. The ZIP includes `SHA256SUMS`, the legacy RTC guide and the migration tool. [Previous stable release](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.1)

Tested NDS SHA-256 `e2f09e553c2aef3d60ea850bc26e95581db9403e85d87ef4138f01e7726d3f89`. [Tested code](https://github.com/GimoXagros/GBARunner3/commit/495a51e40f6fdfb50a82b19efb9014e758062e21)
