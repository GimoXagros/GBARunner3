# GBARunner3 Custom v0.2.5

This BlocksDS release reduces SD traffic and improves audio delivery on High
in Pokémon Unbound v2.1.1.1. In English and Korean Ace replays, combat began
sooner and the first field reload needed fewer reads than in test build
`8611514`. [Download the ZIP](https://github.com/GimoXagros/GBARunner3/releases/download/custom-v0.2.5/GBARunner3-Custom.zip) · [Issue #39](https://github.com/GimoXagros/GBARunner3/issues/39)

## Updating

Back up your saves, matching RTC sidecars and settings. From v0.2.4, replace
only `GBARunner3.nds` in your launcher's usual folder. The 304 config defaults,
save format and RTC format are unchanged. Keep [v0.2.4](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.4)
and the backups for rollback. For a new install, copy the defaults to
`/_gba/configs/` without overwriting personal changes and supply your own
`/_gba/bios.bin`. No game, save or BIOS is included.

## Changes since v0.2.4

- The recognized High mixer uses prebuilt interpolation loops when the
  instruction cache, template and padding checks pass. A stereo reserve
  built during quiet intervals covers late delivery without replaying old
  samples. It can add up to two mixer frames (about 33.5 ms) of delay.
  Longer stalls can still exhaust it. High quality and HBlank remain enabled.
- Ordinary ROM reads now give active cache slots another chance before
  replacement. The 1 MiB SD cache used to hold duplicate copies of data
  already present in the 2 MiB executable area. After boot patches, the
  recognized mixer with direct FLASH1M and dynamic JIT off can use the
  unmodified pages directly. Pinned pages keep their own backing. Four
  pages containing mixer hooks or executable padding stay separate.
- The old field history only saw misses. With a full list it lost track
  of other resident pages, while refreshing too many field pages during
  battle displaced combat data. Keep at most 16 ongoing credits and take
  a snapshot after both full and sparse loads. On the next field load,
  refresh only pages still present, then give active music tracks priority.
  No extra storage reads are scheduled.

## Paired Ace replays on High

Each cell compares [test build 8611514](https://github.com/GimoXagros/GBARunner3/commit/86115143dc2d1c95e8305d111963e11f27f318a0) → v0.2.5.
The maintainer reported good sound and perceived speed on **2DS + DSpico
with 8611514**. All numbers below come from instrumented melonDS with
matching ROM, starting save and command hashes in each pair.

| Mode and language | VS to combat (frames) | Reads in 2,400 frames¹ | Combat duration (frames) | All combat reads | Return reads² |
| --- | ---: | ---: | ---: | ---: | ---: |
| DS Korean | 231 → 226 | 411 → 295 | 4,013 → 4,185 | 588 → 429 | 142 → 107 |
| DSi SD Korean | 211 → 208 | 375 → 280 | 4,033 → 4,203 | 623 → 445 | 136 → 108 |
| DS English | 228 → 222 | 547 → 203 | 4,575 → 4,456 | 1,008 → 355 | 132 → 113 |
| DSi SD English | 211 → 209 | 435 → 205 | 3,733 → 4,469 | 629 → 358 | 134 → 108 |

¹ Count 4 KiB reads during the first 2,400 combat frames, starting at
callback `0x08011101` after VS (`0x080D2E6D`). ² Count the first 300 frames
after leaving combat. Each eight-sector count matched the cache load counter.
Use equal windows for comparisons. The input script can produce different
battle lengths, so total combat reads alone cannot establish speed.

The [earlier comparison](https://github.com/GimoXagros/GBARunner3/blob/custom-v0.2.5/docs/blocksds-ace39-field.md)
started at `60a2fe6`. Its Korean DS window took 386 reads and its English
return took 113 on DS and 110 on DSi SD. All three regressions are gone in
these runs. Korean DS repeats within the early window fell from 156 to 91
versus `8611514`. Reads from the first 2 MiB fell from 48 to zero there and
from 17 and 18 to zero on the two English returns. The remaining reads
include other ROM data as well as audio.

Three additional DS English input timings (u7, u8, u11) recorded
544 → 199, 410 → 201 and 410 → 187 reads. DSi DLDI English recorded
474 → 206. These four controls end in combat. Across all eight equal
windows, reads fell from 3,606 to 1,776 and repeats from 1,641 to 246.

For a direct comparison with the previous stable **v0.2.4**, the same
DS English and Korean runs took 279 → 222 and 288 → 226 frames to enter
combat. Return reads fell from 182 → 113 and 195 → 107 respectively.

## Verification and limits

- From 300 frames before VS through the end of each replay, both channels
  recorded zero ARM7 FIFO misses, stale reads and out-of-order fresh reads.
  A few intervals reached 1.68–1.69 burst periods, followed by a transfer
  within 0.37 periods. The four long runs ended with matching word totals.
  See the [measurement method](https://github.com/GimoXagros/GBARunner3/blob/custom-v0.2.5/docs/blocksds-ace39-continuity.md#how-to-check).
- Both DS High saves resumed in new processes. English required confirmation
  of the existing RTC warning. Unbound Medium, Lazarus and Emerald Seaglass
  also saved and resumed. Each 128 KiB file changed on save and remained
  byte-identical on reload. Clock accuracy was outside this test.
- Two clean BlocksDS check builds matched the tested binary. Linked ARM
  tests cover all 512 linear page entries, exclusion guards, DMA crossing
  a patch boundary, CLOCK, IRQ exclusions, audio and storage. The mixer
  differential matched 180 cases per language.
- The final NDS still needs listening checks on 2DS + DSpico and native
  DSi SD. Compare High and Medium during entry, several turns, field
  dialogue and saving. Card latency and audible output can vary by device.

## Build identification

- [Application source 7b34208](https://github.com/GimoXagros/GBARunner3/commit/7b34208108869ae8b9a2c46b9b2b5bf340296162) · [BlocksDS build instructions](https://github.com/GimoXagros/GBARunner3/blob/custom-v0.2.5/docs/blocksds.md)
- `GBARunner3.nds` size 238,592 bytes
- NDS SHA-256 `353a837d5905854e310296a30158eea85b5c15fccdfa35eb5a04d27321bd6f32`

The package includes `SHA256SUMS`. Release CI rebuilds the archive from
the tagged files and the pinned NDS, then compares it byte for byte.
The separate devkitARM nightly build uses a different toolchain.
