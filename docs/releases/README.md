# Releases and tags

Download [GBARunner3-Custom.zip](https://github.com/GimoXagros/GBARunner3/releases/latest/download/GBARunner3-Custom.zip)
for the latest stable version. The [v0.2.0 release record](custom-v0.2.0.md)
summarizes the FLASH1M, RTC and storage changes and the physical-device and
emulator results.

## Stable release history

| Release | Role |
| --- | --- |
| [v0.2.0](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.0) | Recommended stable |
| [v0.1.7](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.7) | Previous stable / rollback |
| [v0.1.6](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.6) | Historical stable |
| [v0.1.5](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.5) | Historical stable |
| [v0.1.4](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.4) | Historical stable |
| [v0.1.3](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.3) | Historical stable |
| [v0.1.2](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.2) | Historical stable |
| [v0.1.1](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.1) | Historical stable |
| [v0.1.0-rc5](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.0-rc5) | Historical stable |

The v0.1.0-rc5 entry was published as a stable release despite its tag name.
For the earlier candidate work, see the [features carried forward in v0.2.0](custom-v0.2.0.md#features-carried-forward-from-earlier-candidates),
the [RC3 storage validation record](custom-v0.1.3-rc3.md), and the [v0.1.8
hardware test record](custom-v0.1.8-hardware-test.md). Candidate tags preserve
the original source. The `archive/` tags preserve investigation snapshots.

## Branch policy

`develop` is the default integration branch. Create temporary topic branches for
new work and remove them after review/merge. Release tags preserve exact published
source, so completed release branches need not remain active. Superseded PR #5/#6
are closed historical attempts, not pending changes to merge. See the
[repository maintenance record](../repository-maintenance-2026-10-02.md).
