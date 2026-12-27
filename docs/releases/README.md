# Releases and tags

Download [GBARunner3-Custom.zip](https://github.com/GimoXagros/GBARunner3/releases/latest/download/GBARunner3-Custom.zip)
for the latest stable version. The [v0.2.5 release record](custom-v0.2.5.md) covers High audio, battle entry and SD reads in Unbound.

## Stable release history

| Release | Role |
| --- | --- |
| [v0.2.5](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.5) | Recommended stable |
| [v0.2.4](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.4) | Previous stable / rollback |
| [v0.2.3](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.3) | Historical stable |
| [v0.2.2](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.2) | Historical stable |
| [v0.2.1](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.1) | Historical stable |
| [v0.2.0](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.2.0) | Historical stable |
| [v0.1.7](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.7) | Historical stable |
| [v0.1.6](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.6) | Historical stable |
| [v0.1.5](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.5) | Historical stable |
| [v0.1.4](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.4) | Includes the v0.1.3-rc1, rc2 and rc3 history |
| [v0.1.3](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.3) | Historical stable |
| [v0.1.2](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.2) | Historical stable |
| [v0.1.1](https://github.com/GimoXagros/GBARunner3/releases/tag/custom-v0.1.1) | Includes the v0.1.0-rc1 and rc5 history |

For the earlier candidate work, see the stable release notes linked above,
the [RC3 storage validation record](custom-v0.1.3-rc3.md), and the [v0.1.8
hardware test record](custom-v0.1.8-hardware-test.md). The public tag list contains the stable releases above.

### Historical test sources

| Retired tag | Source commit |
| --- | --- |
| `custom-v0.1.0-rc4` | [`6691cb3`](https://github.com/GimoXagros/GBARunner3/commit/6691cb37a0d1d4bcc5478286da2c792840c852ad) |
| `custom-v0.1.3-rc2` | [`fd7018c`](https://github.com/GimoXagros/GBARunner3/commit/fd7018c27e9aa655e56004592f096698a1f08bce) |
| `archive/kh-save-select-investigation-2026-09-05` | [`5b92f70`](https://github.com/GimoXagros/GBARunner3/commit/5b92f70216c6a7b730b3ea29427439dcaa28802b) |
| `archive/rtc-persistence-prototype` | [`e8b5567`](https://github.com/GimoXagros/GBARunner3/commit/e8b5567461f76960d5f34c3396f3c8620fee0644) |
| `archive/seaglass-menu-clock-v018` | [`3346f9e`](https://github.com/GimoXagros/GBARunner3/commit/3346f9eef4c1606c0ba7e84ba8037e49a8a87c47) |

## Branch policy

`develop` is the default integration branch. Create temporary topic branches for
new work and remove them after review/merge. Release tags preserve exact published
source, so completed release branches need not remain active. Superseded PR #5/#6
are closed historical attempts, not pending changes to merge. See the
[repository maintenance record](../repository-maintenance-2026-10-02.md).
