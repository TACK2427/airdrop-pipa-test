# Repack and boot locally

Boot and iPhone-to-tablet transfer have been reported working by the device
owner; tablet-to-iPhone transfer remains untested. See [VALIDATION.md](VALIDATION.md).
This source repository supplies no boot images, firmware, tool binaries, or
device backups. Generate the files locally from your own matching inputs.

## Inputs

- A boot image from the intended `V816.0.6.0.TKXMIXM` installation that already
  contains Magisk. The helper deliberately requires header v3, a gzip ramdisk,
  and the matching firmware fingerprint.
- The stock DTBO from the same installation.
- The raw `Image` produced by [BUILD.md](BUILD.md), not `Image.gz-dtb`.
- Native `magiskboot` and the pinned AOSP `avbtool.py` described in
  [sources.lock.json](../sources.lock.json).

For example, keep the private input files in ignored `inputs/`:

```text
inputs/boot-magisk.img
inputs/dtbo.img
```

The supplied boot files used during development were identical and both
already contained Magisk. Use your own input's actual ramdisk state rather
than relying on a filename. The helper preserves that ramdisk and creates an
exact rollback copy of the input boot image; it does not create a factory
unrooted image.

## Prepare tools

The pinned magiskboot executable is **aarch64** and was tested on the aarch64
Linux build host. On other architectures, use a compatible native Magiskboot
with the same commands. Downloaded tools stay local:

```bash
mkdir -p .work/boot-tools
curl -fL https://raw.githubusercontent.com/rodriguezst/Flashable_UEFI_Installer/d91f5b8c79f936f6effff5556be3692eb1fa530f/magiskboot \
  -o .work/boot-tools/magiskboot
curl -fL 'https://android.googlesource.com/platform/external/avb/+/761178607206f4cb2af79ed9eec52d8cbd814adb/avbtool.py?format=TEXT' \
  -o .work/boot-tools/avbtool.b64
base64 --decode .work/boot-tools/avbtool.b64 > .work/boot-tools/avbtool.py
echo '5c7580473ef33ee193cb6dfef0ae3a33d7e52c28ecb95c8a6cfd9f361df550a0  .work/boot-tools/magiskboot' | sha256sum -c -
echo 'e5a664a38db623da00f080219bc0ee60a640a9dc4a872803616fae4938ac749b  .work/boot-tools/avbtool.py' | sha256sum -c -
chmod +x .work/boot-tools/magiskboot
```

## Generate boot files

From the repository root:

```bash
python3 scripts/repack-nabu-boot.py \
  --boot inputs/boot-magisk.img \
  --dtbo inputs/dtbo.img \
  --kernel .work/Releases_nabu_Kuugo/arch/arm64/boot/Image \
  --magiskboot .work/boot-tools/magiskboot \
  --avbtool .work/boot-tools/avbtool.py \
  --out artifacts/fastboot-nabu
```

The helper only operates on local files; it contains no adb/fastboot actions.
It checks the header, kernel bytes, compressed Magisk ramdisk, metadata, and
the recomputed embedded AVB hash. Outputs are:

| Local file | Purpose |
| --- | --- |
| `boot-crosspair-magisk.img` | Compact image for temporary `fastboot boot` |
| `boot-crosspair-magisk-flash.img` | Same payload padded to the input partition size, with a new unsigned embedded hash |
| `boot-previous-magisk.img` | Exact input boot image for restoration |
| `dtbo-stock-backup.img` | Exact input DTBO backup; keep the stock DTBO installed |
| `manifest.json`, `verification/` | Integrity results, hashes, and tool output |

The initial matching inputs had a 128 MiB boot partition and seven DTBO
overlays. The compact output was about 49.9 MiB. New builds can differ in size.
Keep these generated/private files out of Git.

## Temporary test first

Use current Android SDK Platform Tools on the computer connected to an
already-unlocked nabu. Enter bootloader fastboot, using Power + Volume Down
or `adb reboot bootloader`. Open a terminal alongside the generated images:

```sh
fastboot devices
fastboot getvar product
fastboot getvar current-slot
```

Confirm `nabu` and record the current slot. Then:

```sh
fastboot boot boot-crosspair-magisk.img
```

This requests a RAM boot without changing the boot partition. Keep the
current slot's existing **DTBO and vendor_boot** in place. Both the supplied
and replacement kernels had no appended DTB; header v3 uses DTBs from
`vendor_boot`. The repack helper creates no replacement vendor boot image.

If the compact image is rejected before execution and the bootloader supports
a partition-sized download, the full image can also be tried temporarily:

```sh
fastboot boot boot-crosspair-magisk-flash.img
```

After Android starts, check the release and root, then normal Wi-Fi/tablet
functions before entering Transfer mode:

```sh
adb shell uname -r
adb shell su -c id
adb shell su -c 'grep -w wma_inject_frame_via_vdev /proc/kallsyms'
```

A normal reboot after a temporary test returns to the installed boot image.
If startup hangs, return to the bootloader with the hardware buttons. A
bootloader `Booting OKAY` message alone does not prove Android started.

## Persistent fallback and restoration

Use this when RAM boot is unsupported, or after a successful temporary test
when persistence is wanted. If the bootloader accepts the image but Android
hangs, flashing the same payload does not resolve that runtime failure.

Keep the rollback image on the connected computer. Query the slot again:

```sh
fastboot getvar current-slot
```

For current slot **a**:

```sh
fastboot flash boot_a boot-crosspair-magisk-flash.img
fastboot reboot
```

For slot **b**, use `boot_b`. Change only the current boot slot. Keep the
other slot, DTBO, `vendor_boot`, `vbmeta`, and userdata in place. No unlock or
wipe is part of this procedure.

Restore slot **a** with:

```sh
fastboot flash boot_a boot-previous-magisk.img
fastboot reboot
```

Use `boot_b` if that was the slot changed. This boot-only procedure does not
require a DTBO restore; its input backup is retained for separate recovery.

## Integrity and compatibility limits

The tested repack preserved header/padding except kernel size, the original
compressed Magisk ramdisk, Android 13/October 2024 boot metadata, verity and
encryption settings, salt, rollback values, A/B flags, and vbmeta flags `0`.
The input Magisk image's stale embedded hash was recomputed. Algorithm `NONE`
is unsigned metadata, not an OEM signature or locked-bootloader support.
No vbmeta flash or verification-disable flags are introduced.

The stock kernel was `4.14.180`; the candidate is Kuugo `4.14.336`. Stock
loadable-module compatibility and comprehensive Android-feature testing are
not established. Preserve the matching stock firmware and device trees.

References: [AOSP boot headers](https://source.android.com/docs/core/architecture/bootloader/boot-image-header),
[AOSP fastboot](https://android.googlesource.com/platform/system/core/+/refs/heads/main/fastboot/README.md),
[Magisk tools](https://topjohnwu.github.io/Magisk/tools.html), and
[AVB](https://android.googlesource.com/platform/external/avb/+/refs/heads/main/README.md).
