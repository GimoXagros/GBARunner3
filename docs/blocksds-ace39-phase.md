# Unbound High audio from the Ace dialogue through the return to the field

Local BlocksDS test build. Compare with [Ace39](blocksds-ace39.md) at `ff39b3a`,
using the same instrumented melonDS build and copied issue 39 saves.

## What was repeating

On DS, the earlier refill fix removed duplicate ARM7 requests. ARM9 could still
read a slot that the game had not rewritten. Ten of the twelve missed slots
in the short runs coincided with a skip followed by a second write to the
same slot. The game selected its output from a live VCount countdown **after**
the mixer callbacks. A tick during that interval changed the destination.
In two other cases the VBlank mix was skipped while a reverb update held
the sound lock. Remembering the previous index alone could leave every
subsequent mix a slot late. Sampling at VBlank entry also failed when
VCount and VBlank were already pending together.

After combat, the field loader can go more than three frames without
producing a mix. This also happened with no SD reads in the middle of the
gap. Other long mixes coincided with multiple ROM cache misses. A count of
storage reads cannot determine whether new samples reached the FIFO.

## What changed

Only the fingerprinted Unbound v2.1.1.1 VBlank, mixer and SoundMode routines
in the in-memory executable copy qualify. The short SoundMode path updates
a single reverb byte without taking the busy lock. Other updates keep the
original operation. Each SWI checks its return address. The Thumb JIT
scans the continuations explicitly because it stops at a patch SWI.

In High mode, the producer advances through three 448-byte slots by completed
mixes. It invalidates a slot before writing, then grants DMA1 and DMA2 one
read each on return. Each channel clears its own flag after 28 transfers of
16 bytes. A periodic DMA rearm preserves the current position. Playback
initially waits for a second slot. When there is no fresh data, the reader
holds its position and fades the last signed sample to zero over 16 samples.
Longer waits can be audible. The reader resumes when fresh data arrives.
No HBlank, audio-rate, ROM file, BIOS or save-format changes are needed.

## Verification

Run `make -C code -f Makefile.blocksds check` with the
[BlocksDS environment](blocksds.md). Linked tests cover both FIFOs,
revocation and one-shot publication, rearm, signed fade, fresh resume,
mode fallback, wrong SWI sites, flags and register preservation.

For local playback, use identical ROM, BIOS, settings, copied save and
button sequence in each pair. Align to VS, then to combat callback
`0x08011101`. Count a 16-byte burst as stale if any byte has not been
rewritten since its previous DMA read. Count identical nonzero bursts on
channel A separately. A FIFO miss is a separate ARM7 event. The CSV's
`excess_a` and `excess_b` contain four times the number of real DMA bursts
minus the number of FIFO words fetched. A negative difference divided
by four estimates how many bursts needed fallback. Allow for the words
in flight at a window boundary. A zero stale count does not prove
continuous sound.

### DS results

Ten English input offsets and two Korean offsets, per channel. Each pair
uses the same input sequence. The first three numeric columns count stale
bursts. The last column counts storage requests across runs.

| DS | Before VS | Entry | Combat | Median entry, frames | Reads in 2,400 frames |
| --- | ---: | ---: | ---: | ---: | ---: |
| EN | 168 → 0 | 0 → 0 | 112 → 0 | 274.5 → 281 | 4,999 → 5,143 |
| KR | 28 → 0 | 28 → 0 | 0 → 0 | 282 → 288 | 1,168 → 1,151 |

The channel A nonzero repeats followed the same counts. Neither build
missed a FIFO refill in these windows. The new reader needed roughly 12–13
fallback bursts per channel across the English runs and 5 across the
Korean runs. An alternative that moved DMA stop handling out of ITCM
reduced English storage requests to 4,575 but needed about 193 fallback
bursts and took 285 frames to enter combat. We kept the lower-gap build.

Keep the 300 frames before VS, entry, and the recorded battle disjoint.
`vs` and `battle2400` are subsets. Storage comparisons use only the first
2,400 combat frames. Longer runs use repeated A inputs through combat,
the first 300 frames from the return callback (`0x080568e1`), the field
and the subsequent save. Combat duration and turn outcomes can differ.
The original save is never the output of a test.

| Extended DS run | Stale per channel, VS to end | Of which in first 300 exit frames | Nonzero repeats A, VS to end | Unfinished slots before reuse |
| --- | ---: | ---: | ---: | ---: |
| EN u0, 24,429 frames | 346 → 0 | 234 → 0 | 346 → 0 | 9 → 0 |
| KR k3, 24,432 frames | 373 → 0 | 233 → 0 | 378 → 0 | 8 → 0 |

In the candidate both channels consumed 28 bursts in each of 18,155 EN
and 18,815 KR completed slots. There were no early reads, pointer jumps
or FIFO misses. Around 167 EN and 194 KR bursts per channel needed
fallback over the extended windows. About 150 and 151 of these fell in
the first 300 exit frames. The longest intervals between real transfers
were 1.43 and 1.14 frames. These cumulative counts do not describe a
single silence. Both saves reloaded into the field in fresh processes.
The English replay needed extra acknowledgements for the in-game RTC
warning. No clock accuracy or persistence test is implied.

### DSi at 133 MHz

Stale bursts, nonzero repeats A and FIFO misses stayed at zero before VS,
on entry and in the observed combat for all three routes. One pair per
route. A changed turn outcome can change storage activity.

| Route | Entry, frames | Reads in 2,400 frames | Wait in frame units | Estimated fallback bursts per channel, whole window |
| --- | ---: | ---: | ---: | ---: |
| EN SD | 225 → 227 | 501 → 492 | 52.93 → 51.90 | ~1 |
| EN DLDI | 233 → 235 | 505 → 572 | 79.42 → 90.29 | ~28 |
| KR SD | 227 → 228 | 556 → 672 | 58.73 → 70.93 | ~0 |

An experimental DSi bypass reintroduced 56 stale bursts per channel on
EN DLDI. We excluded that build. The tested fix runs in either mode.
Keep the original Ace39 binary for DSi comparisons where the lower
I/O of the earlier build matters. DSi field return was not tested.

### Regression checks

The fresh build and incremental build match the tested NDS
(`17e41417a2f4e1472f065b5c7ccf2b070dcee77331503c6140f67aeaa90b6f2e`).
Lazarus, Unbound and Seaglass each wrote a 128 KiB save and reloaded it
in a new process. The Lazarus city banner, two Lazarus grass encounters,
a Seaglass encounter and Korean Cloud Burst (90 to 81 on the timer)
also ran. Two additional Lazarus grass offsets produced no encounter
and were excluded from the encounter count.

These are emulator observations. Check music and input on 2DS + DSpico and
DSi with separate save copies, including the transition back to the field.
