# Building GBARunner3 Custom with BlocksDS

The [v0.2.4 release](releases/custom-v0.2.4.md) uses the BlocksDS application.
The default makefile, nightly builds and GoogleTest NDS still use devkitARM.
Both builds use the same game settings, save files, RTC sidecars and libtwl
revision. The initial port measurements below predate the release.

## Build and verify

Use a checkout without spaces. Install [BlocksDS](https://blocksds.skylyrac.net/docs/setup/windows/),
GNU Make 4.3 or later, and Python 3. The checks also use Unicorn and pyelftools.
The tested Windows setup used MSYS2, blocksds-toolchain 1.22.3-1, Wonderful
arm-none-eabi GCC 16.2.0, binutils 2.46.1 and picolibc. Run these commands in
the SDK shell from this branch's root. Set PYTHON=python on the make command
line if that is the name of the Python executable in your PATH.

```sh
git submodule update --init --recursive
export WONDERFUL_TOOLCHAIN=/opt/wonderful
export BLOCKSDS="$WONDERFUL_TOOLCHAIN/thirdparty/blocksds/core"
python3 -m pip install unicorn==2.1.4 pyelftools==0.32
make -C code -f Makefile.blocksds -j8 check
```

For a standalone SDK, set BLOCKSDS to its core directory instead.
Omit `check` for a build with only the banner check. The application is
`code/build/blocksds/GBARunner3.nds`. The `clean` target removes only
`code/build/blocksds`. Clean after changing SDK versions.

## What changed

- Both SDK startup routines complete their IPC exchange before the existing
  libtwl handshake. The ARM9 bootstrap overrides the SDK's default FIFO setup
  and passes launcher arguments to the hypervisor. ARM7 keeps the existing
  storage, sound and RTC services. The linker checks the DLDI slot at
  `0x03800000` and reserves the ARM7 stacks.
- The core keeps its own ARM9 startup, allocator and memory map. The linker
  exposes both constructor arrays to picolibc. Fixed dispatch tables still use
  the exact object sections expected by the assembly. The compiler limits
  inlining in DmaTransfer.c to fit ITCM while keeping -O2 on the DMA path.
- The packed DSi ARM7 code uses the BlocksDS NWRAM-A window at `0x03000000`.
  The tests check the header mapping and both DS and DSi startup paths with
  simulated peripheral replies. The DS-mode game replays use a separate
  instrumented melonDS build.
- The banner writer preserves the BMP indices, including transparent index 0.
  Each splash object palette is limited to 16 colors.

## Testing on hardware

Keep your working v0.2.3 executable. Use a second filename for v0.2.4
and a separate directory with copies of the ROM, save and any RTC sidecars.
Keep the same settings and BIOS. Check cold boot, a path with spaces, both
grass encounters, the Lazarus city transition, Unbound Ace at High quality
and Cloud Burst past Ready. Check for sound breakup during saves. Wait for
all writes to finish, power down normally, then start again and confirm the
latest progress. Check DSi SD and DS flashcart launches separately.

## Performance follow-up

See [the optimized test build](blocksds-optimization.md) for paired timing,
audio buffer reuse, and remaining hardware checks.

## Initial port validation (b475c8e)

The test NDS is 233,984 bytes. Its SHA-256 is
`7beaf5cb9230a685dec606ac6e5bed9e38ea32d45d6e5292ceca68f69aef1c4e`.
Two clean builds (-j1 and -j8) produced the same bytes. A separate rebuild
with devkitARM r65 reproduced the 235,008-byte release NDS
`46c4658435559243d4f662df8211b291893e999dc15c0c9451944370516cf818`.
ARM9 ITCM use changed from 32,744 to 32,624 bytes. The DTCM layout still
occupies 16 KiB. ARM7 ELF text, data and BSS together increased from 41,964
to 45,220 bytes. Both ARM9 heaps span 44 KiB.

These medians count emulated DS frames on a local, instrumented melonDS.
Smaller numbers indicate shorter waits. The save window starts at the first
write and includes the last write. City counts frames with the split-screen
callback. Battle counts from the first transition callback to battle entry.

| Scene | Inputs | devkitARM | BlocksDS |
| --- | ---: | ---: | ---: |
| Lazarus save | 16 | 534.5 | 524.5 |
| Seaglass save | 1 | 175 | 173 |
| Unbound EN save | 1 | 235 | 239 |
| Lazarus city | 2 | 190 | 191 |
| Lazarus grass | 3 | 164 | 165 |
| Seaglass grass | 3 | 72 | 73 |
| Unbound Ace High EN | 10 | 281 | 285 |
| Unbound Ace High KR | 2 | 291.5 | 277 |

For Lazarus grass, one input needed a longer walk on both replays to obtain
a matched pair. With the initial 18 passes only two pairs had encounters.
Their medians were 162 and 165.5. The extended walk excludes time spent
waiting for the encounter from the transition metric.

Each of the 18 BlocksDS saves advanced a generation with all 14 sections.
A new emulator process reloaded each save and preserved its bytes. The
measured save windows plus 40 frames on each side had no Direct Sound FIFO
misses. The Korean Cloud Burst countdown advanced past Ready.

At High quality, repeated nonzero DMA1 reads during the 450 frames after VS
remained at 28 across the English runs and increased from 0 to 28 across the
Korean runs. Later counts changed from 337 to 285 in English and 226 to 252
in Korean. The late windows end at the input script boundary and differ in
length. No reads left the ring buffer. These counters cannot establish
audibility. Physical storage, DSi loaders, cold boots and sound on 2DS +
DSpico still need hardware testing.
