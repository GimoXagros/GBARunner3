# GBARunner3 Custom

![GBARunner3 custom logo](logo.png)

A GBA Hypervisor for DS. GBARunner3 runs Game Boy Advance software on Nintendo
DS-family hardware through direct execution, instruction patching and hardware
emulation. This custom distribution builds on
[Gericom/GBARunner3](https://github.com/Gericom/GBARunner3); compatibility varies
by title, ROM revision, console mode, storage device and launcher.

> **Unofficial fork.** GBARunner3 Custom is independently maintained by
> GimoXagros and is not an official Gericom release. Gericom clarified on
> December 29, 2026 that distributing modified source and compiled `.nds`
> builds through this fork's GitHub Releases is fine provided it is clearly
> identified as unofficial. See [the distribution permission record](LICENSE.md#unofficial-fork-and-distribution-permission)
> for the scope and existing copyright and component-license conditions.

## Current stable release

[GBARunner3 Custom v0.2.5](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.5)
improves High audio delivery and reduces SD reads during the first Ace battle
and field return in Pokémon Unbound v2.1.1.1. English and Korean entered
combat faster in paired DS and DSi SD melonDS runs. The maintainer reported
good sound and speed on 2DS + DSpico with the preceding test build `8611514`.
The final cache changes still need hardware listening checks.
[Release notes and measurements](docs/releases/custom-v0.2.5.md) · [Issue #39](https://github.com/GimoXagros/GBARunner3/issues/39)

## Installation

1. Download [GBARunner3-Custom.zip](https://github.com/GimoXagros/GBARunner3/releases/download/custom-v0.2.5/GBARunner3-Custom.zip) from the stable release page and check its hashes.
   Back up existing `.sav`, `.g3rtc*` files and personal settings.
2. Copy `GBARunner3.nds` to the location expected by your launcher.
3. Compare and merge the included 304 `_gba/configs` files into `/_gba/configs`
   on the SD card, preserving personal changes.
4. Place a legally obtained GBA BIOS at `/_gba/bios.bin`.
5. Launch a `.gba` file through a frontend that passes its ROM path to
   GBARunner3, such as a DSpico/Pico Launcher file association.

No ROM, BIOS or save is included. The fallback ROM path is `/rom.gba` when the
frontend does not supply one. The package does not install a global
`gbarunner3.json` or a diagnostic executable.

## Saves and RTC

Game saves remain ordinary adjacent `.sav` files; RTC data is not appended to
them. Modern RTC state uses `.g3rtc2`, `.g3rtc2.tmp` and `.g3rtc2.bak` sidecars.
Fresh installations and valid modern RTC state need no conversion.

Legacy `.g3rtc` records require explicit adoption of a selected stored snapshot
using [`tools/rtc_migrate.py`](tools/rtc_migrate.py). Its default inspection is
read-only. Old BCD values may be lossy, so migration cannot reconstruct the
original clock or historical elapsed time. Read the
[RTC upgrade guide](docs/releases/RTC-v0.1.5.md) before proceeding; the
[compatibility contract](docs/rtc-legacy-compatibility.md) explains the technical
format and policy. Do not delete RTC files to bypass a conflict.

Storage, save and RTC errors can stop execution. There is no automatic retry or
recovery UI. To roll back to v0.1.4, use matching pre-upgrade backups: v0.1.4 does
not read `.g3rtc2`, and changes to legacy files can cause a later upgrade conflict.

## Hardware evidence and remaining limits

The maintainer confirmed that Pokémon Emerald Seaglass v3.0 runs on a Nintendo
2DS using the v0.2.0 application. The photos show Littleroot Town, a battle and
the Start menu with SAVE selected and 10:01 PM displayed. In a separate test,
both Emerald Seaglass v3.0 and Pokémon Lazarus v2.0 restored saved progress
after a fresh launch in a locally corrected melonDS DS-mode core.
[Hardware reports](https://github.com/GimoXagros/GBARunner3/issues/28) ·
[Test conditions](docs/releases/custom-v0.2.0.md)

A game can set the cartridge clock independently of the console clock. Seaglass
resets the cartridge clock when registering a new game, so the first reading
can be midnight. Version 3 RTC records preserve the fraction of a second and
pending seconds across restarts. Back up matching sidecars before downgrading.
[RTC protocol and timing](docs/rtc-s3511a-protocol.md)

Earlier 3DS + DSpico reports cover elapsed time in Pokémon Emerald and saving,
reloading and clock operation in Pokémon Unbound v2.1.1.1. Those reports describe
earlier builds. Other console setups, full playthroughs and physical storage
failures still require testing. [Unbound hardware report](https://github.com/GimoXagros/GBARunner3/issues/28#issuecomment-7011919179)

## Configuration

`/_gba/gbarunner3.json` is optional; missing settings use defaults. Per-title
settings use `/_gba/configs/GAMECODEVV.json`, where `GAMECODE` is the four-character
GBA code and `VV` is its two-digit revision. Preserve unrelated personal settings
when updating. See [`configs`](configs) for examples and
[patch-address validation](docs/config-patch-addresses.md) for address syntax.

Settings cover display placement, JIT/cache options, manual patch addresses,
BIOS-intro skipping, DS-mode ARM9 clock selection and forced save type. The old
RC2 `enableCenterAndMask=false` comparison was not a general flicker fix; see
the [historical v0.1.3 record](docs/v013-release.md).

## Building

For the v0.2.5 application, follow the [BlocksDS setup](docs/blocksds.md).
Use the release tag and its pinned submodule.

```sh
git clone --recursive https://github.com/GimoXagros/GBARunner3.git
cd GBARunner3
git checkout custom-v0.2.5
git submodule update --init --recursive
make -C code -f Makefile.blocksds -j4 check
```

The application is `code/build/blocksds/GBARunner3.nds`. The default
`make -C code debug` and nightly workflow still use the devkitARM
reference toolchain (`devkitpro/devkitarm:20241104`) and build the
separate GoogleTest NDS. [Reference build audit](docs/build-reproducibility.md)

## Issues and credits

Report custom-release problems in
[this fork's issue tracker](https://github.com/GimoXagros/GBARunner3/issues).
Include the exact build/NDS hash, console mode, launcher/storage setup, ROM game
code and revision, save type, configuration and reproduction steps. Do not
upload ROMs, BIOS files or personal saves. The [work list](TODO.md) distinguishes
current verification gaps from historical upstream issue comparisons.

See [contributors and attribution](CONTRIBUTORS.md) for the original project,
custom distribution and dependency credits. The upstream repository has no
repository-wide license grant; read [LICENSE.md](LICENSE.md) before modifying or
redistributing source or binaries.
