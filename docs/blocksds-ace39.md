# Unbound High audio during the Ace battle

[Issue 39, follow-up](https://github.com/GimoXagros/GBARunner3/issues/39#issuecomment-8037749101)
reports stutter and distorted music **after** the transition on DSi.
The baseline is [BlocksDS-opt](blocksds-optimization.md) at `1706f50`.
This is a local diagnostic build for v0.2.3.

See the [DS mixer follow-up](blocksds-ace39-phase.md) for the remaining
repeated reads, field return tests and DSi comparisons.

## Two independent timing problems

1. ARM7 checked the Direct Sound write offset before the pending flag.
   If ARM9 filled the FIFO and cleared the flag between those loads, ARM7
   could request the same refill again. That advances the PCM reader ahead
   of the writer even when the FIFO never underflows. Check the pending flag
   first. In the linked ARM7 regression, completing a pending request after
   the offset load triggers an extra IPC write on the baseline and none
   after the fix. With just the ARM7 change and identical ARM9 executable
   bytes, all three DSi battle traces stopped reading unwritten data.
2. The game normally stages PCM on the stack. When space runs out, individual
   signed loads from the ROM window can each cause a data abort. The BlocksDS
   path for the fingerprinted v2.1.1.1 mixer copies a resident span into
   1,536 bytes of aligned scratch memory. It checks the load site, active
   mixer lock, 448-sample mode, cursor order, page, size and guest restore
   sequence. The copy includes the interpolation endpoint. The game restores
   its own ROM cursor. Cache misses and failed checks retain the byte path.
   No pointer into a replaceable page survives the copy.

The BlocksDS cache gives HiCode and ROM DMA pages a second chance on
replacement for the same ROM fingerprint. It scans at most twice, skipping
nested reader slots, permanent allocations and the interrupted IRQ range.
Other titles keep the original replacement policy but share reference
bookkeeping and a smaller HiCode loop unroll. The ARM7 ordering fix is
shared across games and toolchains. HBlank and High quality remain enabled.
ARM9 ITCM has only eight bytes free in this build.

## Reproduction and scope

Run `make -C code -f Makefile.blocksds check` using the
[BlocksDS setup](blocksds.md). The linked tests include an interleaved
refill, scratch bounds, register restoration, mapping replacement, and
cache victim selection with nested readers and protected IRQ ranges.

The paired traces used local instrumented melonDS, matching BIOS, settings,
ROM, copied issue save and inputs on each route. Both sides use the same
ARM9 interpreter correction to commit LDRSB writeback only on a successful
read. DSi direct boot also enables SD/MMC in SCFG_EXT. These harness changes
are external to the NDS. Earlier traces using a different interpreter
are not interchangeable with these results.

Set Unbound v2.1.1.1 to High and replay the first Ace encounter. Check the
448-sample setting from VS onward. Align to the first combat callback
(`0x08011101`) after VS. Count a stale 16-byte DMA burst when any byte
has not been rewritten since the previous read. FIFO underflow, identical
samples, and a mix crossing VBlank measure different events. The battle
window ends at the end of the recording, which can precede the end of
the fight. Compare storage reads in the first 2,400 battle frames only.

## Paired findings

| 133 MHz DSi route | VS to combat, frames | Reads in 2,400 frames | Storage wait in frame units | Stale bursts A+B, combat trace |
| --- | ---: | ---: | ---: | ---: |
| EN SD | 228 → 225 | 732 → 501 | 74.48 → 52.93 | 181 → 0 |
| EN DLDI | 241 → 233 | 718 → 505 | 110.13 → 79.42 | 239 → 0 |
| KR SD | 234 → 227 | 855 → 556 | 87.07 → 58.73 | 233 → 0 |

There was one paired run per route. Within the fixed 2,400 frames,
the three A+B totals combined went from 456 to zero. Over the longer
observed combat windows they went from 653 to zero. Wait time is
accumulated ARM9 ticks divided by ticks per frame, not dropped frames.
Some mixes still took longer than a frame. In the 300 frames before VS,
EN reads increased from 66 to 86 on SD and from 80 to 85 on DLDI.
A control that only marked HiCode pages reintroduced 56 repeated channel A
bursts before VS on DSi DLDI and 28 per channel during combat on DSi SD. It was excluded.

DS mode used ten English and two Korean input offsets. Per-channel stale
counts below are sums over runs. The pre-VS, entry and recorded combat
windows do not overlap.

| DS route | Reads in 2,400 combat frames | Before VS (300 frames) | VS to combat | Combat trace | Mixes crossing VBlank in combat |
| --- | ---: | ---: | ---: | ---: | ---: |
| EN | 6,575 → 4,999 | 56 → 168 | 28 → 0 | 112 → 112 | 1,731 → 785 |
| KR | 1,580 → 1,168 | 28 → 28 | 0 → 28 | 28 → 0 | 566 → 218 |

Two English offsets still missed two 448-byte slots each in combat.
Do not infer a general DS audio fix. Fewer storage requests cannot guarantee
the guest producer meets every VBlank deadline. The earlier English dialogue
and Korean entry regressions require hardware follow-up.

The candidate also passed copied 128 KiB save and new-process reload checks
for Lazarus, Unbound and Seaglass. Other replay checks covered the Lazarus
city banner, two Lazarus grass encounters, one Seaglass encounter and the
Korean Cloud Burst timer after Ready. One additional Lazarus grass route
did not trigger an encounter and is excluded. These are emulator observations.
Retest with separate save copies on DSi and 2DS + DSpico before drawing
conclusions about audible dropouts or frame pacing on hardware.
