# Unbound High and the first field reload after Ace

For the follow-up on the Korean combat and English return regressions,
see [v0.2.5](releases/custom-v0.2.5.md).

This local BlocksDS test compares [the scalar ROM hit build](blocksds-ace39-cache.md)
at `60a2fe6` with the candidate below. Both use the same two-frame audio
reserve. No ROM, save, configuration or mixer changes are required.

## Why the Korean return regressed

The field callback (`0x08056809`) records **misses**. The first load
filled all 40 entries. With scalar ROM hits counted, the second Korean
load missed only on page `0x9F4` at DS frame 3,598 and DSi frame 3,599.
That one miss restarted the list. It left no record of the field pages
already in memory. The English replay had no miss on that visit and
kept the earlier list. Preserving all 40 entries throughout combat in
a trial raised Korean DS reads from 386 to 746 in 2,400 frames.

Keep at most 20 ongoing credits to leave room for combat. When the
field loader finishes with a partial list, copy the 256 resident ROM
page IDs (512 bytes) on the next miss outside the loader. At the first
miss of the next field visit on High, replace the previous scene's CLOCK
flags with credits for those IDs that are still mapped. Then credit the
active music tracks. The snapshot is a hint and may contain unrelated
pages. The lookup uses current mappings and skips invalid IDs. It
neither schedules reads nor pins memory. The existing mixer fingerprint,
victim exclusions and IRQ protection remain in force.

Count pages present both before battle setup and at battle exit that
were evicted and requested again in the next 300 frames. This fell from
15 to 3 on Korean DS and 10 to 2 on Korean DSi SD. The English replay
trades a larger reload for fewer reads during combat.

## Replays

Instrumented melonDS used copies of the issue 39 save with Unbound
v2.1.1.1 on High. Each pair matched the ROM, initial save and input
script by SHA-256. Entry starts at the first VS callback (`0x080D2E6D`)
and ends at combat (`0x08011101`). Count eight-sector reads, each
4 KiB, and compare with the cache load counter. The return window starts
at the first frame outside combat and lasts 300 frames.

| Route | Entry frames | Reads in 2,400 frames | Combat frames | Combat reads | Return reads | VS through return reads |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| DS KR | 231 → 231 | 386 → 411 | 4,181 → 4,013 | 678 → 588 | 149 → 142 | 920 → 822 |
| DSi SD KR | 211 → 211 | 403 → 375 | 4,159 → 4,033 | 704 → 623 | 146 → 136 | 939 → 848 |
| DS EN | 230 → 228 | 590 → 547 | 4,595 → 4,575 | 1,085 → 1,008 | 113 → 132 | 1,287 → 1,227 |
| DSi SD EN | 211 → 211 | 595 → 435 | 4,993 → 3,733 | 1,178 → 629 | 110 → 134 | 1,373 → 848 |

Combat duration varies with the scripted inputs. To compare equal
windows, Korean DS reads at 1,200, 2,400 and 3,600 frames were
215 → 203, 386 → 411 and 543 → 487. The extra 25 at 2,400 comprise
14 more distinct starting sectors and 11 more repeats. The DS return
still exceeds the older `37a9281` result of 139 by three reads.
English return reads rose by 19 on DS and 24 on DSi SD.

Four shorter English controls ended in combat.

| Route | Entry frames | Reads in 2,400 frames |
| --- | ---: | ---: |
| DS u7 | 228 → 226 | 601 → 544 |
| DS u8 | 228 → 227 | 590 → 410 |
| DS u11 | 229 → 229 | 603 → 410 |
| DSi DLDI | 216 → 216 | 648 → 474 |

Across the eight equal windows, reads fell from 4,416 to 3,606 (18.3%).
Repeat reads fell from 2,396 to 1,641 (31.5%). The DSi DLDI control
does not cover field return.

## Checks and limits

* Two clean `make -C code -f Makefile.blocksds check` builds matched
  the NDS used for the replays. Linked ARM9 tests exercise full and
  sparse visits, remapping, invalid slots, the High guard, one-time
  credit replacement and track priority before victim selection.
  The mixer differential matched 180 cases per language.
* From 300 frames before VS through each run, neither channel showed an
  ARM7 FIFO miss, stale source, out-of-order fresh read or a spacing gap
  above 1.68 burst periods. The [per-channel checks](blocksds-ace39-continuity.md#how-to-check)
  counted 32 buffered bursts per channel on Korean DS return, eight on
  English DS and none on either native SD return. On English DS frame
  9,647 the cumulative difference briefly reached five 32-bit words on
  both channels and returned to zero within two frames. Local spacing
  stayed below 1.14 periods. The reserve still caps extra buffering at
  about 33.5 ms.
* Both High DS runs continued for more than 24,000 frames. They saved
  and resumed in fresh processes, with an extra confirmation sequence
  for the existing English RTC warning. Unbound Medium, Lazarus and
  Seaglass also saved and resumed. Each of the five 128 KiB saves
  changed after saving and remained byte-identical across the reload.

NDS SHA-256
`0c8350517ed876e09ab71064bceed415739471db5c8b4e5f4eeef8612e2c5d93`.

For hardware comparison keep the previous NDS, back up saves and RTC
files, and replace only the NDS. Check High from VS through the first
field dialogue and saving on 2DS + DSpico and DSi native SD. Actual
card latency, speaker output and audible continuity remain unverified.
