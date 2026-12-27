# Unbound High audio continuity after v0.2.4

For the smaller reserve, faster mixer and extended DSi checks, see
[the latency follow-up](blocksds-ace39-latency.md).

Local BlocksDS experiment on top of [the v0.2.4 mixer changes](blocksds-ace39-phase.md).
The test image is for the existing v0.2.4 installation. Keep the original NDS
and back up the save and RTC files before switching builds.

## Why a silent interval was possible

The mixer publishes 448 bytes per channel at a time. DMA consumes them in
28 bursts of 16 bytes. A long guest callback can exhaust the published slots.
The reader then ramps down to zero without advancing. ARM7 still receives
FIFO words, so its missed-refill counter can stay at zero during the gap.

* During the fight, active score pages could be evicted together. The cache
  now gives resident song, voice group and active track pages a second chance.
  This needs the validated Unbound mixer and player layout. The extra check never
  loads absent pages, pins new pages or dereferences guest-supplied pointers.
* On return, a trace showed 24 fixed-source DMA3 fills of 4 KiB across
  tile VRAM. A word fill replaces 49,152 per-halfword transfers in that
  sequence. It is shared by BlocksDS games only for aligned spans within
  a single direct tile-mode bank and a canonical RAM source. The final
  transfer register still contains the replicated halfword.
* Loading the map and starting the next song can still delay production.
  During a matching all-zero burst in both channels, extend that existing
  pause by one burst and queue subsequent data. Each late request drains
  one queued burst without rereading RAM. The cap is six mixer frames
  (2,688 samples per channel, about 100 ms). This can delay effects relative
  to the picture. No reserve is added during nonzero stereo output.
  A longer stall, or one before a quiet interval, can still reach the fade.
* A pending sound request can see the brief `0x8440` control value during
  rearm. Bypassing the queue there played a later sample before older queued
  ones. Use the same credit and reader in this window. Explicit FIFO resets
  discard pending audio. Periodic rearm preserves the cursor.

The audio path requires the existing published-ring fingerprint. The guest
sample rate, on-disk ROM, HBlank handling and save format are unchanged.

## How to check

Run `make -C code -f Makefile.blocksds check` with the [BlocksDS environment](blocksds.md).
Linked ARM9 tests exercise the two-bank fill and fallback cases, track residency,
IRQ exclusions, both FIFO channels, single-byte nonzero samples, queue wrap,
rearm, reset, release of a slot, exhaustion, signed fade and fresh resume.

Use copies of the issue 39 save, Unbound v2.1.1.1 EN and KR, the same inputs
and High in each pair. These observations use a locally instrumented melonDS.
The probe records the normal ARM9 transfer on v0.2.4. On the candidate it
records the queue output, distinguishing fresh reads and queued output by
the source argument. Check the old transfer path for bypasses. For each
channel, count interrupted 16-byte intervals from their timestamps and
cross-check against ARM7 words fetched divided by four. A partial transfer
can straddle the window. Separately check the rewrite mask and the source
sequence on every fresh read. These counts measure scheduling, not loudness.

Align at VS, then combat callback `0x08011101`, then the first callback
after combat. Start 300 frames before VS and use 300 frames for the first
return window. The extended runs continue through dialogue and a save.

## Results

Both the clean and incremental builds produced NDS SHA-256
`06310c8e78f277d7c06bbd5366208e3150e28635f0ecfdbfd36085cc98847642`.
The reference NDS was `17e41417a2f4e1472f065b5c7ccf2b070dcee77331503c6140f67aeaa90b6f2e`.
ROM, initial save and button command hashes matched in all eight pairs.

| DS extended run | Measured frames | Fallback in first 300 return frames per channel | Fallback in full window per channel | Queued bursts used on return / later | VS to battle frames |
| --- | ---: | ---: | ---: | ---: | ---: |
| EN u0 | 24,429 | 150 → 0 | 167 → 0 | 119 / 31 | 279 → 285 |
| KR k3 | 24,432 | 151 → 0 | 194 → 0 | 110 / 134 | 288 → 307 |

Counts are cumulative. The two long reference runs had no in-battle
fallback. The additional DS inputs below reproduce it. In the longer KR
run, the mixer still ran late often enough to use 244 buffered bursts
over several pauses. Timing and combat outcomes can change between runs.

| Battle only | Fallback per channel | VS to battle frames |
| --- | ---: | ---: |
| DS EN u7 | 1 → 0 | 281 → 292 |
| DS EN u8 | 8 → 0 | 288 → 287 |
| DS EN u11 | 3 → 0 | 282 → 287 |
| DSi EN DLDI | 7 → 0 | 235 → 236 |
| DSi EN SD | 0 → 0 | 227 → 232 |
| DSi KR SD | 0 → 0 | 228 → 233 |

No stale reads, source jumps or ARM7 FIFO misses were observed in the
candidate windows. One u8 channel B interval at frame 8301 was 1.68 burst
periods, followed by 0.37. The source wrapped in sequence and the FIFO
word total matched. This was jitter with no missing transfer. DSi coverage
ends in combat. Battle entry is slower on most routes, especially DS KR.

The extended saves changed on disk and loaded in new processes. The English
run required extra inputs to acknowledge the existing in-game RTC warning.
Separate Lazarus, Unbound and Seaglass checks also wrote and reloaded
128 KiB saves. No clock accuracy or hardware listening test was performed.

On 2DS + DSpico, compare the same save and High setting against v0.2.4.
Listen through the Ace battle, return, dialogue and save. Check whether
menu effects lag input. Repeat after switching sound quality away from
High and back. Keep the original saves separate.
