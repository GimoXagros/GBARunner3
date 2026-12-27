# Unbound High and SD cache reuse in the Ace battle

For subsequent changes, see [field return after the Ace battle](blocksds-ace39-field.md).

This local BlocksDS test follows the [two-frame build](blocksds-ace39-latency.md)
at `37a9281`. It keeps the mixer, the two-frame reserve (at most about
33.5 ms of additional buffering), and the field loader's 40-page limit.

## Why the card was busy

Across eight replays the first 2,400 combat frames went from 4,367 reads
on v0.2.4 to 5,933 on the two-frame build. Of the 1,566 extra reads,
1,463 (93%) were repeat requests for a sector range already read in that
window. The faster mixer also changes how much guest work fits into a frame.

The shared 1 MiB cache has 256 slots. CLOCK can give a recently used
slot another pass when looking for a victim. DMA and code mappings already
report accesses. On High, a miss also refreshes resident field pages so
that returning from combat costs fewer reads. But the ordinary ARM9 ROM
load handlers returned on a hit without recording it. Even a page used
thousands of times could lose its turn to a page being kept for later.
For example, Korean page
`0x231` was loaded eight times in 2,400 frames despite over 34,000
recorded word accesses. The counts cover ROM data of all kinds.

Cutting the field allowance to 20 pages in an experiment caused missing
audio transfers in the Korean replay. A separate replacement history
also lost transfers. Both were dropped.

## Fix and checks

When the existing mixer fingerprint matches at boot, redirect six ARM
returns in ITCM to mark the physical slot used by a successful byte,
halfword or word load. Keep the condition on each branch. The helper
checks the backing address against the cache before writing the existing
16-bit reference flag. The rest of the cache policy stays in place. The
change adds no per-page metadata, prefetch, ROM file edits or new settings.
Other games keep the original return instructions.

The linked ARM9 test checks word alignment of the address table, the
original six returns, the resulting branch targets and conditions, and
36 load cases including mirrors, rotated halfwords, miss paths, both
edge slots and backing outside the cache. An early build with a misaligned
table failed this check and was discarded. Both clean builds passed
`make -C code -f Makefile.blocksds check`. The guest mixer differential
test passed 180 cases per language.

## Matched replays

Instrumented melonDS used copies of the same issue 39 save and Unbound
v2.1.1.1 on High. Compare the ROM, initial save and input script hashes
within each pair. Count frames from the first VS callback `0x080D2E6D`
to combat `0x08011101`. Count eight-sector reads in the next 2,400 frames
and cross-check them against the cache load counter. Count repeats by
subtracting distinct starting sectors within each run. Arrows compare
`37a9281` with this candidate.

| Route | Entry frames | 4 KiB reads | Repeat reads |
| --- | ---: | ---: | ---: |
| DS EN u0 | 234 → 230 | 720 → 590 | 450 → 338 |
| DS KR k3 | 231 → 231 | 785 → 386 | 506 → 145 |
| DS EN u7 | 232 → 228 | 724 → 601 | 463 → 349 |
| DS EN u8 | 234 → 228 | 713 → 590 | 443 → 338 |
| DS EN u11 | 232 → 229 | 712 → 603 | 442 → 351 |
| DSi SD EN | 210 → 211 | 719 → 595 | 439 → 334 |
| DSi SD KR | 212 → 211 | 826 → 403 | 547 → 149 |
| DSi DLDI EN | 221 → 216 | 734 → 648 | 472 → 392 |

Over the eight fixed windows, reads dropped from 5,933 to 4,416 (25.6%),
and repeats from 3,762 to 2,396 (36.3%). DS English still exceeded v0.2.4
on u0 (590 vs 545). DSi SD English entry took one extra frame vs the
two-frame build and 16 fewer than v0.2.4. In the first 1,200 combat frames
of that DSi profile, mixer callbacks rose from 1,131 to 1,137 and the
interpolation loop used 91.91 frame equivalents vs 92.58.

The four extended replays also read fewer pages over the whole battle.
At matched inputs the English battles reached different HP values at the
same checkpoints. Battle length includes turns and dialogue, so use the
fixed window for comparison.

| Route | Combat frames | Combat reads | First 300 return frames, reads |
| --- | ---: | ---: | ---: |
| DS EN | 4,317 → 4,595 | 1,254 → 1,085 | 140 → 113 |
| DS KR | 4,496 → 4,181 | 1,468 → 678 | 139 → 149 |
| DSi SD EN | 4,552 → 4,993 | 1,324 → 1,178 | 135 → 110 |
| DSi SD KR | 4,430 → 4,159 | 1,567 → 704 | 138 → 146 |

## Sound and saves

Use the [per-channel checks](blocksds-ace39-continuity.md#how-to-check)
from 300 frames before VS. The DS runs lasted 24,429 and 24,432 frames.
The DSi SD runs lasted 12,579 and 12,582. The other four ended in combat.

* No ARM7 FIFO miss, stale source or out-of-order fresh read appeared
  in any of the eight windows. The first 300 return frames used 24 and
  39 buffered bursts per channel on DS, zero and 25 on DSi SD.
* The 1.68-period spacing check flagged both DS EN channels at frame
  10,323, channel B on DS KR at 14,743 and 17,553, and channel B on
  DSi SD EN at 8,533. Each interval was
  followed by one of 0.19–0.36 periods. The cumulative difference between
  ARM7 fetches and source transfers stayed within one 16-byte burst per
  channel at frame boundaries. No sustained delivery gap was detected.
* Both High DS saves changed on disk and loaded in new processes.
  English still needed extra input for the existing RTC warning. Unbound
  Medium, Lazarus and Seaglass also saved and reloaded. All five 128 KiB
  saves were unchanged by the reload.

Test NDS SHA-256
`aa0b16ff04d6f6664ff7f2452442a00966bec6a20b31dcca775247ab58bf464a`.

Keep the previous NDS and back up saves and RTC files. Replace only the
NDS. Compare High from VS through the Ace battle, field dialogue and
saving on 2DS + DSpico and DSi native SD. Check the Korean return in
particular. Physical card timing, audible quality and speaker latency
remain unverified.
