# GBARunner3 work list

The recommended stable release is [v0.2.4](docs/releases/custom-v0.2.4.md).
The maintainer verified the v0.2.1 save and Cloud Burst fixes on a 2DS with DSpico ([#35](https://github.com/GimoXagros/GBARunner3/issues/35)).
This is a maintenance work list, not a live query of upstream issues.

## Completed through v0.1.5

- [x] Integrate sequence-owned storage results and logical 4 KiB save-signature
  search (PR #15/#19), plus checked save I/O (PR #18), in v0.1.4. Legacy drafts
  #5/#6 were superseded and closed; they are not pending release work.
- [x] Integrate PR #16 RTC BCD correction, explicit legacy-state adoption and
  the ARM946 L4 boot fix in v0.1.5. Modern RTC state uses `.g3rtc2` sidecars;
  `.sav` format remains unchanged.
- [x] Record the user's 3DS + DSpico report of normal boot/saving and Pokemon
  Emerald elapsed RTC time across save, exit, wait and restart on candidate
  `22fb48dfeca7575804476abf5f1a5c2a707ae606`. The v0.1.5 runtime matches that
  candidate; its final banner was not separately hardware tested.
- [x] Publish v0.1.5 with the custom launcher banner, preserved transparent icon,
  pinned build verification and public package checksum verification. See the
  [release record](docs/releases/custom-v0.1.5.md) and release page for evidence.

## Remaining verification and development

- [ ] Retest v0.2.4 on hardware with the reporter saves. Listen during FLASH
  saves (#35), check the city banner and grass battles (#38), then play
  several turns of the first Ace battle at High quality (#39).
- [ ] Measure short audio gaps during Unbound field loads and late ROM reads.
  Compare native DSi SD with DLDI and check audio timing against video.
  See [the Ace replays](docs/releases/evidence/v0.2.4/README.md).

- [ ] Broaden device, launcher, ROM revision and save-type coverage. Record exact
  build/ROM hashes and distinguish boot, gameplay, save, restart and load results.
- [ ] Extend RTC hardware coverage beyond the reported Emerald elapsed-time
  test: date rollover, 12/24-hour mode, weekday, independent game offsets, explicit
  legacy adoption, downgrade/re-upgrade conflicts and failure handling.
- [ ] Validate physical storage errors and interrupted writes under a dedicated
  developer test plan with disposable data. Normal boot/saving does not verify
  these paths; automatic retry/recovery UI is not implemented.
- [ ] Complete the historical B8CJ progression beyond the specifically recorded
  `Main Menu -> New Game -> Save Slot` observation. Do not infer a full playthrough.
- [ ] Reproduce issue-specific EEPROM V124, patched-ROM, timing, graphics and
  audio reports before declaring fixes. Historical issue numbers below are leads,
  not current upstream status or v0.1.5 failure confirmations.
- [ ] Keep the pinned toolchain reproducible and investigate latest-toolchain
  compatibility separately; see [build audit](docs/build-reproducibility.md).
- [ ] Resolve repository-wide licensing with the relevant copyright holders;
  [LICENSE.md](LICENSE.md) records the existing grant limitations.

## Historical investigation and release checklists

**Archive scope:** the comparison below began with the 2026-09-05 upstream
snapshot (95 issues open at that time) and accumulated pre-v0.1.5 release notes.
Its issue states, checkboxes, branch/PR labels, "current" wording and hardware
claims describe those historical baselines only. It is retained as investigation
evidence, not a current upstream issue inventory. In particular, PR #16 is now
merged, PR #5/#6 are superseded, and v0.1.5 was the stable release at that date. The
completed/current sections above take precedence for this fork's release status.
No linked upstream issue is claimed closed by this cleanup.

Upstream issue snapshot date: 2026-09-05; release status updated 2026-09-13

Compared baselines:

- upstream `Gericom/GBARunner3:develop`: `ecaa817815d9761745606592f04affe5ee9c3731`
- current custom release `custom-v0.1.2`:
  `dd3f44be5e9412ba29f3d831fc236dcc6016b71e`
- hardware-verified custom rc5: `967730a0db710f9d90dbd70907223d3f75e25a81`
- 95 open upstream issues at the snapshot date

An open issue is not marked fixed merely because this branch contains related
code. `Partial` means an implementation exists but a stated condition is still
missing. `Retest` means the branch could affect the symptom, but the exact issue
input and route have not been verified on rc5.

### custom-v0.1.3 stable status

- [x] Record the user's confirmation that both distortion and flicker disappeared
  after removing the temporary display-comparison config and restoring defaults.
- [x] Correct the comparison interpretation: `enableCenterAndMask=false` changes
  presentation but does not stop VBlank capture/bank housekeeping.
- [x] Prepare the normal RC1-equivalent runtime for stable publication, with
  diagnostics and Draft PR #5/#6 excluded. Release identity is checked by the
  publication workflow; see the [release record](docs/v013-release.md).
- [ ] Broader hardware playthrough/save/restart/load, RTC recovery and physical SD
  error propagation remain open. Symptom recovery does not close those items.
- [ ] Root cause of the originally reported flicker remains unproven. No generic
  display/IRQ production fix is claimed or required for this observed recovery.

The following RC1 checklist is historical; its stable baseline was `custom-v0.1.3`.

### custom-v0.1.3-rc1 release status

- [x] Audit release base `504a2d67177d6e4432c51addfeabaa07b9996654` and prepare
  RC documentation without changing runtime, configs or submodule revisions.
- [x] Publish [custom-v0.1.3-rc1](https://github.com/GimoXagros/GBARunner3/tree/6503f9bd1e5143904be3769f930db9fd3fd8f466)
  as a Pre-release after required build/test gates; independently downloaded and
  verified its public ZIP. Exact source, workflow and hashes are recorded in
  [historical build record](docs/history/custom-build-history.md).
  This completion record is a documentation update after the immutable RC tag.
- [ ] Complete new RC hardware validation: B8CJ slot selection after Save Slot,
  intro, gameplay, save, restart and load; RTC cold start and interrupted-write
  recovery; wider compatibility. No additional hardware pass is claimed.
- [ ] Keep Draft PR #5 and #6 excluded until their own outstanding gates pass.
  Their production changes and tests are outside this RC.

`custom-v0.1.2` was the stable release when RC1 was published. RC publication
was an automated-verification milestone, not a new hardware compatibility certification.

### Completed in custom-v0.1.2

- [x] **Fix the reported B8CJ New Game transition.** The generic fix preserves
  mapped high-ROM Thumb state, selects the correct cached halfword, resolves
  dynamic Thumb JIT metadata and patch writes to the SD-cache backing block, and
  unmaps hicode before whole instruction-cache invalidation. Nintendo 3DS +
  DSpico testing passed `Main Menu -> New Game -> Save Slot` with NDS SHA-256
  `CC09916848C6FB92092DB15D5D8EBDA21F4543A63589804F44268D2D810601CE`.
  Later progression remains a separate open verification item below.

### P0: release and integration blockers

- [x] **Persist RTC state per game** — Implemented for
  [#30](https://github.com/Gericom/GBARunner3/issues/30). The branch now stores
  RTC offset, weekday, status, and interrupt state in a versioned, checksummed
  per-ROM `.g3rtc` sidecar. Temporary/backup recovery and host-clock rollback
  behavior have regression coverage. Hardware cold-start and recovery testing
  remains in **Expand RTC verification** below.
- [ ] **Retest exact Emerald and Emerald-derived failures** — Retest
  [#164](https://github.com/Gericom/GBARunner3/issues/164),
  [#193](https://github.com/Gericom/GBARunner3/issues/193),
  [#194](https://github.com/Gericom/GBARunner3/issues/194),
  [#195](https://github.com/Gericom/GBARunner3/issues/195),
  [#203](https://github.com/Gericom/GBARunner3/issues/203),
  [#204](https://github.com/Gericom/GBARunner3/issues/204), and
  [#207](https://github.com/Gericom/GBARunner3/issues/207). rc5 enables hicode
  and corrects high-ROM branch targets, and one Korean `BPEE` revision passed,
  but that result does not prove other regions or hacks. Record exact ROM hashes,
  game codes/revisions, configuration, console mode, and first failing state.
- [ ] **Resolve save-path and save-protocol regressions** — Partial/retest for
  [#164](https://github.com/Gericom/GBARunner3/issues/164),
  [#173](https://github.com/Gericom/GBARunner3/issues/173),
  [#198](https://github.com/Gericom/GBARunner3/issues/198), and
  [#206](https://github.com/Gericom/GBARunner3/issues/206). rc5 safely creates
  and initializes adjacent save files on the normal path; failure recovery is
  incomplete, EEPROM V124 still has a source TODO,
  slow in-game save operations and reload behavior are separate consumer paths.
- [ ] **Obtain a repository-wide licensing decision** — Unresolved
  [#200](https://github.com/Gericom/GBARunner3/issues/200) and
  [#208](https://github.com/Gericom/GBARunner3/issues/208). `LICENSE.md` currently
  records the absence of a general grant; only the relevant copyright holders
  can select or grant a repository-wide license.
- [ ] **Make the supported build path reproducible on current toolchains** —
  [#57](https://github.com/Gericom/GBARunner3/issues/57),
  [#148](https://github.com/Gericom/GBARunner3/issues/148),
  [#177](https://github.com/Gericom/GBARunner3/issues/177), and
  [#199](https://github.com/Gericom/GBARunner3/issues/199). Keep the known-good
  `devkitpro/devkitarm:20241104` CI path. Clean serial, -j2 and -j4 builds
  now produce matching NDS hashes after explicit dependency fixes. Official
  Actions use Node 24; existing first-party/third-party warnings remain visible
  in the [build audit and inventory](docs/build-reproducibility.md). The latest
  GCC 16.1.0 image fails in libtwl/calico at `setVectorBase`; its separate manual
  experiment is non-blocking. The conflicting BlocksDS port in PR
  [#178](https://github.com/Gericom/GBARunner3/pull/178) remains separate.

### P1: compatibility work directly adjacent to the current custom release

- [ ] **Extend hardware regression coverage for the high-ROM Thumb/JIT fix.**
  Nintendo 3DS + DSpico testing of build
  `9b991ac9c89e1952b8573f4bf8bc9708bcade92b` (`GBARunner3.nds`
  SHA-256 `CC09916848C6FB92092DB15D5D8EBDA21F4543A63589804F44268D2D810601CE`)
  passed the `[B8CJ][K]` route `Main Menu -> New Game -> Save Slot` and did not
  reproduce the diagnostic build's black scanlines, screen flicker, or irregular
  audio clicks in other tested games. Continue through slot selection, intro,
  gameplay, save, restart, and load, then broaden the title matrix. Keep these
  extended checks separate from the now-fixed reported transition.
- [x] **Reject malformed JSON patch addresses before applying them.** Merged in
  PR #4. Strict 1–8-digit parsing and per-array atomic replacement preserve
  existing/default values on invalid input; all 304 configs and 2,513 addresses
  match. See [format and tests](docs/config-patch-addresses.md).
- [ ] **Finish high-ROM save-signature scanning across 4 KiB boundaries.**
  [Draft PR #5](https://github.com/GimoXagros/GBARunner3/pull/5) contains the
  bounded candidate, 19-signature host corpus and 494 linked ARM cases.
  Underlying SD I/O failure propagation remains a conditional merge gate.
- [ ] **Complete save I/O failure recovery.**
  [Draft PR #6](https://github.com/GimoXagros/GBARunner3/pull/6), audited at
  `7cdc3bf35032515573ad1888f9eeb80bfea19150`, reports 73 host and 45 linked save
  cases passing after its earlier 14-failure draft. It remains excluded from
  this RC. Physical storage-error propagation, target recovery integration,
  interrupted-write durability and hardware exit/concurrency policy remain open;
  passing draft tests are not a complete-integrity claim.
- [ ] **Add ROM-hack source-profile handling** —
  [#185](https://github.com/Gericom/GBARunner3/issues/185) for non-standard
  headers and [#202](https://github.com/Gericom/GBARunner3/issues/202) /
  [#16](https://github.com/Gericom/GBARunner3/issues/16) for streamed patching.
  Identify patched content before selecting save/JIT configuration, and ensure
  patched bytes remain coherent across the linear window and SD-cache reloads.
  Coordinate with upstream patching PR
  [#205](https://github.com/Gericom/GBARunner3/pull/205).
- [ ] **Reproduce Dr. Mario & Puzzle League separately** —
  [#198](https://github.com/Gericom/GBARunner3/issues/198). Verify EEPROM V124
  detection/patching, JIT-on crash, and JIT-off performance as three distinct
  checks.
- [ ] **Expand RTC verification.** Test write/read commands, 12/24-hour mode,
  date rollover, weekday behavior, cold restart, and independent per-game
  offsets. Do not infer these from normal Pokémon Emerald startup.
- [ ] **Convert repeated hardware failures into regression tests.** Preserve
  calculable ARM PC+8/high-ROM mapping cases in the test NDS and keep
  title-specific runtime evidence bound to exact NDS hashes.

### P1: application, documentation, and user experience

- [ ] **Merge and maintain a canonical README/build entry point** —
  [#153](https://github.com/Gericom/GBARunner3/issues/153). This fork now has a
  README; coordinate rather than duplicate open README PR
  [#188](https://github.com/Gericom/GBARunner3/pull/188).
- [ ] **Finish settings and input controls** —
  [#3](https://github.com/Gericom/GBARunner3/issues/3) and
  [#127](https://github.com/Gericom/GBARunner3/issues/127). Display/cache/save
  JSON settings exist; input remapping, emulator actions, sound/channel controls,
  and force-RTC UI remain.
- [ ] **Application feature backlog** — cheats
  [#2](https://github.com/Gericom/GBARunner3/issues/2), return to loader
  [#10](https://github.com/Gericom/GBARunner3/issues/10), sleep
  [#18](https://github.com/Gericom/GBARunner3/issues/18), screenshots
  [#22](https://github.com/Gericom/GBARunner3/issues/22), save states
  [#25](https://github.com/Gericom/GBARunner3/issues/25), media-removal detection
  [#44](https://github.com/Gericom/GBARunner3/issues/44), firmware screen choice
  [#47](https://github.com/Gericom/GBARunner3/issues/47), 3DS RTCom scaling
  [#51](https://github.com/Gericom/GBARunner3/issues/51), bad-header recovery
  [#64](https://github.com/Gericom/GBARunner3/issues/64), visible error codes
  [#116](https://github.com/Gericom/GBARunner3/issues/116), loadable color LUTs
  [#145](https://github.com/Gericom/GBARunner3/issues/145), splash-screen target
  [#149](https://github.com/Gericom/GBARunner3/issues/149), and configurable
  root folder [#197](https://github.com/Gericom/GBARunner3/issues/197).
- [ ] **Clarify project maintenance status** —
  [#201](https://github.com/Gericom/GBARunner3/issues/201). Document the active
  branches, supported build, release policy, and how experimental forks relate
  to upstream.

### P2: cartridge peripherals, saves, and connectivity

- [ ] Multi-save slots [#17](https://github.com/Gericom/GBARunner3/issues/17).
- [ ] Boktai solar level/sensor input
  [#28](https://github.com/Gericom/GBARunner3/issues/28).
- [ ] Load ROMs from Slot-2 [#34](https://github.com/Gericom/GBARunner3/issues/34).
- [ ] EEPROM interchange with open_agb_firm
  [#48](https://github.com/Gericom/GBARunner3/issues/48).
- [ ] GBA Wireless Adapter/RFU
  [#139](https://github.com/Gericom/GBARunner3/issues/139).
- [ ] SD access from GBA homebrew
  [#161](https://github.com/Gericom/GBARunner3/issues/161).
- [ ] Rumble Pak support [#175](https://github.com/Gericom/GBARunner3/issues/175).

### P2: core emulation, timing, JIT, DMA, graphics, and audio

These issues remain open and have no issue-specific rc5 closure evidence. Group
work by causal subsystem before adding per-game exceptions.

- [ ] **JIT/control flow:** Mega Man Zero 4 performance
  [#27](https://github.com/Gericom/GBARunner3/issues/27), JIT detachment
  [#45](https://github.com/Gericom/GBARunner3/issues/45), Rayman
  [#54](https://github.com/Gericom/GBARunner3/issues/54), Sonic Battle
  [#62](https://github.com/Gericom/GBARunner3/issues/62), Hudson collections
  [#75](https://github.com/Gericom/GBARunner3/issues/75), ARM `ldr pc` post-index
  [#76](https://github.com/Gericom/GBARunner3/issues/76), Magical Vacation
  [#110](https://github.com/Gericom/GBARunner3/issues/110), and V-Rally 3 LDM
  writeback [#131](https://github.com/Gericom/GBARunner3/issues/131).
- [ ] **Timing/interrupts/DMA:** Fortress speed
  [#14](https://github.com/Gericom/GBARunner3/issues/14), Final Fantasy VI
  prologue [#19](https://github.com/Gericom/GBARunner3/issues/19), Final Fantasy V
  kick [#40](https://github.com/Gericom/GBARunner3/issues/40), kernel IRQ idea
  [#46](https://github.com/Gericom/GBARunner3/issues/46), cascade timers
  [#91](https://github.com/Gericom/GBARunner3/issues/91), fast-DMA mirroring
  [#98](https://github.com/Gericom/GBARunner3/issues/98), and JOY registers
  [#126](https://github.com/Gericom/GBARunner3/issues/126).
- [ ] **Graphics/cache/streaming:** Super Mario Advance 4 unaligned scroll
  [#11](https://github.com/Gericom/GBARunner3/issues/11), OAM priority
  [#32](https://github.com/Gericom/GBARunner3/issues/32), fragmented-SD Sims
  graphics [#37](https://github.com/Gericom/GBARunner3/issues/37), Dragon Quest
  map [#74](https://github.com/Gericom/GBARunner3/issues/74), SD streaming
  [#136](https://github.com/Gericom/GBARunner3/issues/136), Herbie
  [#155](https://github.com/Gericom/GBARunner3/issues/155), Donkey Kong Country 3
  [#159](https://github.com/Gericom/GBARunner3/issues/159), Sonic Advance 3
  [#181](https://github.com/Gericom/GBARunner3/issues/181), and Shin Megami
  Tensei draw distance [#182](https://github.com/Gericom/GBARunner3/issues/182).
- [ ] **Audio:** Activision Anthology DSi sound
  [#81](https://github.com/Gericom/GBARunner3/issues/81), synchronized stereo
  [#146](https://github.com/Gericom/GBARunner3/issues/146), Sonic Advance
  [#183](https://github.com/Gericom/GBARunner3/issues/183), Golden Sun
  [#190](https://github.com/Gericom/GBARunner3/issues/190), and Rhythm Tengoku
  [#192](https://github.com/Gericom/GBARunner3/issues/192). Normal startup of the
  tested Korean Rhythm Tengoku revision does not close its sound issue.
- [ ] **BIOS/homebrew:** BIOS-free routines
  [#56](https://github.com/Gericom/GBARunner3/issues/56) and 240p-test-mini
  [#65](https://github.com/Gericom/GBARunner3/issues/65).
- [ ] **Remaining game-specific crashes/regressions:** Mario & Luigi
  [#43](https://github.com/Gericom/GBARunner3/issues/43), It's Mr. Pants
  [#58](https://github.com/Gericom/GBARunner3/issues/58), Jet Set Radio
  [#60](https://github.com/Gericom/GBARunner3/issues/60), Angelic Layer SD fetch
  [#61](https://github.com/Gericom/GBARunner3/issues/61), Hamtaro
  [#63](https://github.com/Gericom/GBARunner3/issues/63), Madden
  [#68](https://github.com/Gericom/GBARunner3/issues/68), Super Ghouls 'n Ghosts
  [#69](https://github.com/Gericom/GBARunner3/issues/69), Mario Party Advance
  [#77](https://github.com/Gericom/GBARunner3/issues/77), Earthworm Jim 2
  [#78](https://github.com/Gericom/GBARunner3/issues/78), Hello Kitty
  [#99](https://github.com/Gericom/GBARunner3/issues/99), Kunio-kun collections
  [#100](https://github.com/Gericom/GBARunner3/issues/100), Konjiki no Gashbell
  [#115](https://github.com/Gericom/GBARunner3/issues/115), Muppet Pinball
  [#117](https://github.com/Gericom/GBARunner3/issues/117), Tennis no Ouji-sama
  [#121](https://github.com/Gericom/GBARunner3/issues/121), Virtual Kasparov
  [#122](https://github.com/Gericom/GBARunner3/issues/122), Worms World Party
  [#129](https://github.com/Gericom/GBARunner3/issues/129), Caesars Palace
  [#132](https://github.com/Gericom/GBARunner3/issues/132), Street Racing Syndicate
  [#134](https://github.com/Gericom/GBARunner3/issues/134), Soccer Kid
  [#135](https://github.com/Gericom/GBARunner3/issues/135), and Summon Night 2
  [#168](https://github.com/Gericom/GBARunner3/issues/168).

Jet Set Radio also has an open fix PR
[#209](https://github.com/Gericom/GBARunner3/pull/209); verify its patch against
the current hicode branch instead of duplicating title configuration.

### Verification gates before closing an issue

- Reproduce the original symptom using an identified ROM revision, exact build,
  console/mode, launcher, storage path, configuration, and starting state.
- Separate direct observation from a cause hypothesis. A game merely starting is
  not proof that timing, sound, saves, RTC, or progression works.
- For a fix, connect the faulty input or instruction to the first incorrect state
  and the observed symptom.
- Rerun the exact reproduction after the change and check adjacent affected paths
  plus representative previously working titles.
- Never attach or commit commercial ROMs, patched ROM images, BIOS files, or
  copyrighted saves. Record hashes and lawful patch/reproduction instructions
  instead.

### Strict external patch addresses (2026-09-05)

- Implemented per-array validation and atomic replacement; see [format and verification](docs/config-patch-addresses.md).
- Shipped 304 configs / 2,513 addresses retain their values. Patch mapping and hardware compatibility remain separate checks.

### ROM-hack source-profile design (2026-09-05)

- [Lifecycle audit and upstream #205 conflict map](docs/romhack-source-profile-design.md) documented.
- Source/effective metadata, patch-view transaction, profile selection and save/RTC migration are design proposals, not implemented support.

### EEPROM V124 source audit (2026-09-05)

- [Source research and reproduction checklist](docs/eeprom-v124-research.md) complete; version-selection and wrapper tests added.
- Compatibility, new signatures/masks and issue #198 remain blocked on reproduction; no protocol fix claimed.

### Autonomous maintenance result index (2026-09-05)

See the [task results, evidence and single hardware queue](docs/autonomous-maintenance-20260905.md)
for merged changes, retained drafts and remaining gates. Software-only tests do
not extend the release's hardware verification scope.
