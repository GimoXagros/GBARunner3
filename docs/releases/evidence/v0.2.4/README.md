# Unbound v2.1.1.1 · First Ace battle at High quality

These are complete 256 × 384 melonDS captures of the v0.2.4 binary. The
lower screen is unused. We verified each PNG pixel against the original
emulator capture. The images show progress. The counters below measure
audio delivery. Neither is a listening test.

| DSi SD · Audio settings | DSi SD · Ace | DSi SD · Move selection |
| --- | --- | --- |
| ![High and stereo selected](high.png) | ![Ace sends out Gible](ace.png) | ![Beldum's moves](moves.png) |

| DSi DLDI · Metal Claw | DSi SD · Korean battle |
| --- | --- |
| ![Gible attacks Beldum](turn.png) | ![Korean battle after taking damage](ko.png) |

| DS · After combat | DS · Fresh launch |
| --- | --- |
| ![Back in the field with Prof. Log](field.png) | ![Pokédex available after reloading](restart.png) |

## Replays and counters

We used the [issue #39 save](https://github.com/GimoXagros/GBARunner3/issues/39#issuecomment-7462595338)
on isolated SD copies. Within each pair we checked the game, save seed,
BIOS, settings and input sequence. Both versions use the same local
instrumented melonDS interpreter correction described in [the harness notes](../../../blocksds-ace39.md).
DSi direct boot enables SD/MMC. The older v0.2.3 report uses different
instrumentation. The comparison here reruns the published binary.
The [mixer investigation](../../../blocksds-ace39-phase.md) compares two
intermediate builds. Its baseline is different.

- [DS](ds.csv) covers ten English offsets (`u`) and two Korean offsets (`k`).
- [DSi](dsi.csv) covers one pair per language and storage path, at 133 MHz.
- [Extended DS runs](field.csv) continue through combat, field loading,
  saving and the rest of the recording. Treat these as separate trials.
  The English reload needed additional input to acknowledge an RTC warning.
  Clock accuracy was not tested.

Use the first VS callback and first subsequent combat callback to align
runs. `pre300`, `into` and `battle` are disjoint. `vs` is part of `into`.
`battle2400` is the first 2,400 frames of `battle`. Only compare storage
counts across equal-length windows. `exit_300` starts at the return
callback. Combat duration and turn outcomes can vary.

`stale_a/b` and `unwritten1/2` count 16-byte bursts containing any byte
not rewritten since its last DMA read. `repeat_a` counts identical nonzero
data at the same offset separately. The FIFO miss counters track underflow.
`excess_a/b` is four times the real DMA burst count minus the FIFO words
fetched. A negative value divided by −4 estimates fallback bursts, allowing
for words in flight. `gap_est_a/b` reports this estimate for the longer runs.
The first 300 frames after combat needed approximately 150 and 151 fallback
bursts per channel in English and Korean on v0.2.4. They were spread across
the window. A value of zero for stale reads does not imply uninterrupted
sound.

We verified successful save calls, coverage of changed bytes by recorded
writes and unchanged original seeds. The Korean v0.2.3 trace includes one
pair of adjacent writes followed by a single sync within the same frame.
No private inputs, recordings or raw sample data are included.
