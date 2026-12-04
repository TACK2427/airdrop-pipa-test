# Validation

## Device-owner report

On **2026-11-22**, the device owner reported:

> Kernel booted fine and transfer from iphone to tablet worked (did not try the other way around).

| Behavior | Status |
| --- | --- |
| Kernel/Android boot | Reported working by the device owner |
| iPhone → Xiaomi Pad 5 transfer | Reported working by the device owner |
| Xiaomi Pad 5 → iPhone transfer | Not tested |
| Ordinary Wi-Fi/recovery, suspend, hotspot/P2P, Bluetooth, accessories | No systematic test results recorded |
| Long transfers, repeated sessions, resource exhaustion, and SSR | Not validated on hardware |

The target system is stock HyperOS Android 13 `V816.0.6.0.TKXMIXM`. The tested
kernel build is `4.14.336-Kuugo-v1.0-261121`. The boot method, iPhone model,
channel, file size, duration, and throughput were not recorded with the report.
Do not infer reverse-transfer reliability or complete device compatibility
from this single successful direction. Receiving also involves protocol TX;
the report is not a claim that only RX was exercised.

## Build and host evidence

- Full compile/link and local repository packaging passed using the pinned
  HyperOS1 source and `build-local.sh nabu -j 2` on an aarch64 host.
- Effective config differed from `nabu_defconfig` only in the build script's
  `LOCALVERSION`. No unrelated compiler/kernel fixes were needed.
- The patch applies to pristine files from the pinned target and reproduces
  the nine changed/new `qcacld-3.0` files. Its SHA256 is
  `7af523c0575d85226c558cd7d7533cc37d5527a655f48fd3a55fe999ddce6439`.
- Existing management TX `utils_api.c`, `tgt_api.c`, and core `main.c` are
  byte-identical between the pinned nabu and CrossPair trees.
- GCC 13.3 and Clang 18.1.3 each passed **125 regression cases plus 50,000
  deterministic malformed inputs**, using actual HDD/shared radiotap source.
  ASan, leak checks, and UBSan were enabled except the shared iterator's
  existing signed `1 << 31` shift idiom.
- Checkpatch reported zero errors/format checks and one generic new-file
  MAINTAINERS reminder.
- The locally built `Image` was verified as raw ARM64 EFI; gzip decompression
  matched it, and the linked symbol table contains the global
  `wma_inject_frame_via_vdev` capability symbol.

The originally tested raw kernel `Image` SHA256 was
`8fb944805bdfae641724bcd464099b56083f48a39eb24637018c592d02638db4`.
Rebuilds can differ with timestamps, version suffixes, and compiler versions.
No binary, build log, device image, or backup is distributed in this repository.

## Boot-image preparation checks

The matching supplied boot images used header v3, Android 13/October 2024
metadata, a raw ARM64 EFI kernel, and an existing Magisk ramdisk. Repacking
preserved the header/padding except kernel size and kept the compressed
Magisk ramdisk byte-identical. Android 13's AOSP unpacker independently
recovered the expected kernel and ramdisk. The partition-sized output passed
its recomputed embedded AVB hash check with algorithm `NONE` and flags `0`;
this is unsigned metadata, not an OEM signature.

The supplied stock DTBO contained seven overlays. It and the installed
`vendor_boot` were retained for the boot-only workflow. The earlier built
DTBO had one overlay and was not substituted in that workflow.

Stock's `4.14.180` kernel enables loadable modules/MODVERSIONS. Kuugo's
unchanged nabu config builds drivers in and disables modules. Stock vendor
`.ko` compatibility is not established. A successful boot/receive report
does not prove all stock features remain functional.

## Remaining device tests

1. Send a file from the tablet to an iPhone and record direction, sizes,
   channel, duration, and success/cancellation behavior.
2. Verify ordinary 2.4/5 GHz association, DHCP/IPv6, throughput, sleep/reconnect,
   and Wi-Fi restoration after repeated Transfer-mode cycles and app exit.
3. Verify display/input, audio, charging, Bluetooth, keyboard/stylus,
   suspend/resume, hotspot, and P2P against a baseline.
4. Exercise repeated/long transfers while checking memory, management
   descriptors, drops, and driver/firmware logs.
5. In a suitable test setup, exercise failed starts/submissions and SSR;
   confirm partial starts leave TX stopped and teardown reclaims resources.

See [PORTING.md](PORTING.md) for firmware/driver limits and
[FASTBOOT.md](FASTBOOT.md) for local repacking, temporary boot, and restoration.
