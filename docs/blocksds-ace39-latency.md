# Unbound High audio latency and Ace battle entry

For subsequent changes to combat reads, see the [SD cache follow-up](blocksds-ace39-cache.md).

This local BlocksDS test follows the [six-frame continuity experiment](blocksds-ace39-continuity.md).
The [issue 39 follow-up](https://github.com/GimoXagros/GBARunner3/issues/39#issuecomment-8097701968)
reports slowdown and distortion on High on a DSi using its SD slot. The
six-frame queue was a separate local experiment after v0.2.4.

## What changed

Direct FLASH needs uncached IWRAM because the flash driver copies different
instructions to the same address. Unbound also rewrites its interpolation
loop in IWRAM for each voice. Executing that loop without instruction caching
consumed much of the time available for each High mix. The reserve covered
late delivery, but every queued burst added delay and the queue cost CPU
time even when the game supplied samples on time.

* Build the three fixed variants once from the loaded game's own templates.
  Only the recognized mixer with ROM instruction caching enabled and 1 KiB
  of unused executable mirror space can take this path. Check the mixer
  fingerprint and displaced instruction before redirecting its RAM copy.
  Direct ROM reads keep their original fault PC. The new loops handle
  samples already in IWRAM. The original ROM file stays unchanged.
* Give up to 40 recently loaded field pages a second chance on High. The
  cache stores page indices and rechecks residency on a miss. It does not
  pin those pages or issue speculative reads. This spreads out map loading
  work when combat ends.
* Limit extra buffering to 56 bursts of 16 samples per channel, down from
  168. At 448 samples per mixer frame this is at most two frames, about
  33.5 ms instead of 100 ms. The reserve grows only in existing stereo
  silence. This bound excludes the game's own latency and hardware output.
  The guest quality setting, sample rate and flash cache restrictions stay
  unchanged.

## Matched replays

Instrumented melonDS runs used Unbound v2.1.1.1, copies of the issue save
and High. ROM, starting save and input hashes matched v0.2.4 for all eight
pairs. Count emulated display frames from the first VS callback
`0x080D2E6D` to combat `0x08011101`. Smaller is faster.

| Route | v0.2.4 | Six-frame build | This build |
| --- | ---: | ---: | ---: |
| DS EN u0 | 279 | 285 | 234 |
| DS KR k3 | 288 | 307 | 231 |
| DS EN u7 | 281 | 292 | 232 |
| DS EN u8 | 288 | 287 | 234 |
| DS EN u11 | 282 | 287 | 232 |
| DSi SD EN | 227 | 232 | 210 |
| DSi SD KR | 228 | 233 | 212 |
| DSi DLDI EN | 235 | 236 | 221 |

In DS entry profiles, the six-frame build spent about 4.7 EN and 4.9 KR
frame equivalents in `dma_outputHigh`. That cost alone cannot explain the
19-frame KR difference. KR ran 307 mixer callbacks instead of 288 as the
transition stretched, adding more work. ARM9 time in the interpolation
loop was 88.25 → 89.48 → 22.04 frames for EN and 90.54 → 96.46 → 21.92
for KR, in table order. These are inclusive observations over different
window lengths, not independent causes to add up. The profiler attributes
instruction ticks to 16-byte PC bins at `0x030061D0..0x0300634F` and
`0x023B8000..0x023B83FF`, dividing by 1,123,584 ticks per DS frame
or 2,247,168 per DSi frame.

For the first 1,200 English combat frames on DSi SD, ARM9 time inside the
loop fell from 402.63 to 92.58 frame equivalents. Include both the original
loop and relocated dispatcher and loops. Battle callback hits rose from
1,073 to 1,131. The v0.2.4 Medium control took 209 frames to enter combat
and had 1,137 hits. These counts are timing proxies, not measured FPS.

## Delivery and storage

Use the [same per-channel checks](blocksds-ace39-continuity.md#how-to-check)
starting 300 frames before VS. DS runs lasted 24,429 frames in English and
24,432 in Korean. Extended DSi SD runs lasted 12,579 and 12,582 frames,
respectively. Both languages reached field dialogue on both platforms.
No unserved burst intervals, out-of-order fresh reads, stale reads or
ARM7 FIFO misses were detected in the candidate windows. The first 300
return frames consumed 15 and 41 queued bursts per channel on DS, 14 and
27 on DSi SD. The v0.2.4 DS runs needed 150 and 151 fallback bursts in that window.

With the same two-frame limit and no field priority, DS return still
missed 5 and 43 bursts per channel. At 24 pages the Korean run missed
16 later in the replay. At 40 pages the first 300 return frames needed
140 and 139 cache loads, down from 182 and 195 on v0.2.4. The tradeoff
is more loads during the first 2,400 combat frames, from 545 to 720 in
English and 588 to 785 in Korean. Slow cards may behave differently.

DS High saves changed and the same 128 KiB files reloaded in fresh
processes. English required acknowledging the existing RTC warning.
Unbound Medium, Lazarus and Seaglass also saved and resumed.

## Checks and limits

Run `make -C code -f Makefile.blocksds check` in the [BlocksDS environment](blocksds.md).
For optional local differential checks run
`python tools/tests/test_mixer_phase_elf.py ARM9_ELF EN_ROM KR_ROM`.
All 180 cases per language matched the original accumulator, registers
and flags with synthetic sample inputs. Clean and incremental NDS SHA-256
was `a4261d1b8182ee56040211cc4a23323b5acc33a58ede7ff55b4cc80371c561f1`.

Keep v0.2.4 and backups of saves and RTC files. Replace only the NDS.
Compare menu effects, the Ace battle, field return, dialogue and saving
on 2DS + DSpico and separately on DSi native SD. Check High after a
Medium to High switch. Physical sound quality, input-to-speaker latency
and card timing remain unverified.
