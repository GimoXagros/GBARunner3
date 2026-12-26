# BlocksDS performance follow-up for Custom v0.2.3

See the [Ace battle follow-up](blocksds-ace39.md) for the later Direct Sound fix
and paired DS and DSi results.

The 233,984-byte candidate has SHA-256
`635237313f372ac60405be00ccf0f30ceed930c5a65be4cf9e966d8f2ab99ed4`.
The [build and hardware checklist](blocksds.md) still applies. Two clean
builds with one and eight jobs passed the linked checks and matched byte
for byte. Rebuilding with devkitARM r65 reproduced the original release.
ARM9 ITCM now uses 32,752 of 32,768 bytes. Check the map before adding code.

## Changes confined to BlocksDS

- Shorten the signed ROM load used by the mixer. The fast return handles
  the exact AL/PL LDRSB with writeback. Check the current mapping on every
  read and keep the miss path. Unroll the mapping update by two and align
  the halfword I/O store path.
- Handle a known empty HBlank callback in reserved IRQ table space after
  checking the slot, dispatcher and wrapper. Keep active callbacks, VBlank
  priority and guest dispatch for unknown cases. HBlank stays enabled.
- Handle the FLASH1M byte program command prefix in ITCM. The data write,
  dirty tracking, synchronization and error handling retain their prior paths.

## Paired runs

Medians in emulated DS frames on instrumented melonDS. The baseline is
custom-v0.2.3 and the first port is b475c8e. Save spans include the first
and last write. City measures split-screen callback frames. Battle spans
start at the transition callback and exclude waiting for an encounter.

| Scene | Inputs | devkitARM | First port | Optimized |
| --- | ---: | ---: | ---: | ---: |
| Lazarus save | 16 | 534.5 | 524.5 | 505 |
| Seaglass save | 1 | 175 | 173 | 172 |
| Unbound EN save | 1 | 235 | 239 | 231 |
| Lazarus city | 2 | 190 | 191 | 191 |
| Lazarus grass, identical walks | 4 | 162 | 164 | 160.5 |
| Seaglass grass | 3 | 72 | 73 | 73 |
| Unbound EN Ace High | 10 | 281 | 285 | 281 |
| Unbound KR Ace High | 2 | 291.5 | 277 | 280 |

The matched Lazarus walks use offsets 1, 3, 5 and 11. Including offsets
0 and 7, where encounter timing required longer walks in some runs, gives
163.5 / 163.5 / 160.5. Seaglass had 40 active callback frames in each
grass run. A one-frame difference in the transition does not establish
a sustained frame-rate drop.

All 18 isolated candidate saves advanced all 14 sections in 128 KiB files.
Fresh processes reloaded them without changing the saved bytes. No FIFO
misses appeared within the write window or 40 frames either side.
KR Cloud Burst advanced past Ready and the countdown reached 87 and 83.

## Unbound High audio

Counts below sum repeated nonzero 16-byte DMA1 reads at the same ring
offset across each language's runs. Columns cover the 300 frames before
VS, VS itself, the next 450 frames and the remainder of each replay.

| Language | Build | Before | VS | Next 450 | Later |
| --- | --- | ---: | ---: | ---: | ---: |
| KR (2) | devkitARM | 84 | 0 | 0 | 226 |
| KR | First port | 56 | 0 | 28 | 252 |
| KR | Optimized | 28 | 0 | 0 | 28 |
| EN (10) | devkitARM | 112 | 0 | 28 | 337 |
| EN | First port | 0 | 0 | 28 | 285 |
| EN | Optimized | 280 | 0 | 84 | 28 |

Later windows vary in length. In their first 2,000 frames, KR counts
were zero on all three builds and EN counts were 140 / 201 / 0.
The optimized EN total across all four windows rose from 313 to 392.
The KR residual after VS was one 448-byte slot, offsets 896 through 1328
at frames 8592–8593 on input +3. The writer skipped a slot across a
VBlank change with no ROM misses or waits in frames 8586–8593.
A cache-only fix would miss this case. Forcing a refill or replaying
stale samples would conceal the timing problem.

All 12 optimized Ace replays stayed inside the ring and had no Direct
Sound FIFO misses after startup. Before the first input, the per-channel
startup counts were 4 / 3 / 6 per run. An alternative scanline build
introduced a FIFO miss in EN dialogue and was excluded. Repeated reads
and empty FIFO events are separate metrics. Neither measures audible
quality on a 2DS. Retest EN dialogue, KR late battle and saves on DSpico.
