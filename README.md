# crosspair-nabu

CrossPair-compatible Wi-Fi monitor/injection patches for the **Xiaomi Pad 5
(`nabu`)**, based on Kuugo's `HyperOS1` Linux **4.14.336** kernel. The target
system is stock HyperOS Android 13 **`V816.0.6.0.TKXMIXM`**.

**Device-owner report, 2026-11-22:** the kernel boots and an iPhone-to-tablet
transfer works. **Tablet-to-iPhone transfer has not been tested.** Broader
Wi-Fi, recovery, suspend, and accessory testing remains incomplete. See the
[validation record](docs/VALIDATION.md) for the scope of this result.

This repository contains the patch, build/repack instructions, a boot-image
repack script, and host regression tests. Kernel trees, boot images, firmware,
tool binaries, build outputs, and device backups are generated or supplied
locally and are not tracked.

## What the patch adds

- Monitor-mode transmission of radiotap + raw 802.11 management/data frames.
- An unassociated `wlan_inj*` STA created through the driver's normal lifecycle
  to supply firmware TX state; the monitor MAC remains the AWDL identity.
- Managed WMI transmission with descriptor allocation, DMA completion cleanup,
  balanced object references, failure unwinding, and recovery handling.
- Input validation, hidden-interface isolation, and stale-vdev teardown checks.

The patch adapts CrossPair's QCACLD `5.2.022.12B` implementation to nabu's
`5.2.022.3Y` APIs. It changes only nine files in `qcacld-3.0`.
`qca-wifi-host-cmn` was compared and its matching management TX framework is
reused unchanged. Firmware, nabu defconfig, device-tree sources, and unrelated
Android drivers are not patched.

AWDL/AirDrop runs in [CrossPair](https://github.com/RenzVillegas24/CrossPair)
and its Owly userspace helper. CrossPair requires root and temporarily disables
ordinary Android Wi-Fi during Transfer mode. The plain Kuugo kernel has no
root integration; the repack workflow preserves an existing Magisk ramdisk.

## Build and test

1. Follow [BUILD.md](docs/BUILD.md) to clone the pinned Kuugo source with
   `--depth=100`, apply the patch, and build with the repository's instructions.
2. Follow [FASTBOOT.md](docs/FASTBOOT.md) to repack your own matching boot image,
   try temporary boot, and retain restoration files.
3. Use [the host tests](tests/README.md) to check the actual radiotap parser.

Read the [port design and driver comparison](docs/PORTING.md) before adapting
this patch to a different kernel or firmware. Exact inputs and tool hashes are
recorded in [sources.lock.json](sources.lock.json).

## Contents

| Path | Purpose |
| --- | --- |
| [patches/0001-nabu-crosspair-wifi.patch](patches/0001-nabu-crosspair-wifi.patch) | Patch against the pinned HyperOS1 source |
| [scripts/repack-nabu-boot.py](scripts/repack-nabu-boot.py) | Local Magisk-preserving boot-image repack and verification |
| [tests/](tests/README.md) | Sanitizer-enabled regression harness using target kernel source |
| [docs/](docs/BUILD.md) | Build, boot, design, and validation documentation |

## Credits and license

The target kernel is [Kuugo2002/xiaomi_kernel_nabu](https://github.com/Kuugo2002/xiaomi_kernel_nabu).
The injection design comes from [RenzVillegas24's CrossPair kernel](https://github.com/RenzVillegas24/kernel_xiaomi_raphael)
and [CrossPair project](https://github.com/RenzVillegas24/CrossPair).
See [CREDITS.md](CREDITS.md) for source attribution.

Code in this repository is provided under [GPL-2.0-only](LICENSE), with
upstream copyright and license notices retained in the patch and source.
