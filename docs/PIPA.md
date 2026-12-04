# pipa (Xiaomi Pad 6) port plan

Status: **planning + source recon — nothing built, nothing tested on a device.**
Recon results (2026-12-05) are in [docs/PIPA-RECON.md](PIPA-RECON.md):
pipa sources located, and the nabu patch dry-runs 8/9 files clean against
pipa's qcacld 5.2.022.9 — only `wlan_hdd_main.c` needs two small adaptations.
This repository starts as an unmodified copy of the nabu (Xiaomi Pad 5)
CrossPair port. All upstream files, including `sources.lock.json`, are
kept exactly as-is; pipa work is added in separate commits/files so the
nabu baseline stays diffable against upstream at all times.

## Target

| Item | pipa (Pad 6) | nabu baseline (Pad 5) |
| --- | --- | --- |
| SoC | Snapdragon 870 (SM8250-AC) | Snapdragon 860 (SM8150-AC) |
| Stock kernel | 4.19.157-perf (HyperOS 2 / Android 14) | 4.14.336 (HyperOS 1 / Android 13) |
| Official kernel source | MiCode `pipa-t-oss` (Android 13 generation; no Android 14 branch published) | Kuugo `HyperOS1` tree |
| Wi-Fi | QCA6390 (FastConnect 6800), PCIe / CNSS2 path | WCN3990-family software path (ICNSS / SNOC, ADRASTEA) per `docs/PORTING.md` |
| QCACLD | 3.0, 5.2.022.x generation | 3.0, `5.2.022.3Y` |

## Why this is not a copy-paste port

1. **Different radio transport.** The nabu patch rides the legacy
   ICNSS/SNOC WCN3990-family path. pipa's QCA6390 is a PCIe part driven
   through CNSS2. Whether the same monitor + hidden injection STA
   mechanism exists in pipa's qcacld build — and whether its stock
   firmware accepts it — is the first open question, before any patch
   adaptation.
2. **Different kernel generation.** 4.19 vs 4.14 changes qcacld APIs
   again (the nabu port already had to adapt CrossPair's `5.2.022.12B`
   code to `5.2.022.3Y`; expect the same class of work, sized by the
   actual pipa driver version once read from a device or source).
3. **Firmware acceptance is empirical.** As with nabu, only an on-device
   check can prove the firmware advertises `wmi_service_mgmt_tx_wmi`
   and accepts raw AWDL data frames on the chosen channel. No published
   Gate 0-style result exists for any SM8250 / QCA6390 device
   (checked 2026-12-05).

## Prerequisites (not yet decided by the device owner)

- Bootloader unlock and root (Magisk) are required for any on-device
  step: reading the stock driver/firmware versions, building and
  booting a patched kernel, and running CrossPair's Transfer mode.
  **Creating this repository does not change the device.** Any device
  step is a separate, explicit decision.
- A stock boot image backup and a temporary-boot (fastboot boot) test
  path, following `docs/FASTBOOT.md`, before any flash.

## Planned steps

1. Read-only recon (needs root): record pipa's actual
   `driver_version`, firmware/board-data versions, and the exact
   qcacld version string from `/sys/kernel/wifi/wlan/`.
2. Obtain the matching kernel source: MiCode `pipa-t-oss` plus the
   LA.UM.9.12-generation qcacld-3.0 / qca-wifi-host-cmn tags; confirm
   whether WLAN source is in-tree or a separate vendor repo.
3. Diff pipa's qcacld against the nabu patch's nine touched files;
   list every API divergence before writing the pipa patch.
4. Answer the transport question (PCIe/CNSS2 vs ICNSS/SNOC) from the
   pipa defconfig and HIF code; if the hidden-STA mechanism differs,
   redesign that part instead of forcing the nabu shape.
5. Build-only milestone: patch applies to pristine pipa sources and
   the kernel compiles. No device claims at this stage.
6. Device milestone (only if the owner opts in): temporary boot,
   monitor/injection check, then a single small iPhone → tablet
   transfer, recorded with the same honesty rules as
   `docs/VALIDATION.md` (direction, file size, channel, throughput).

## Known limits carried over from the base

- CrossPair Transfer mode disables ordinary Android Wi-Fi while
  active; this design does not offer Th0rgal-style concurrent
  STA + AWDL operation.
- The nabu transfer report is a single device-owner report
  (2026-11-22, one direction). It is a lead, not proof, for pipa.

## References

- Base port: `yaawaaa/airdrop-nabu-test` (this repo's origin, GPL-2.0)
- CrossPair: https://github.com/RenzVillegas24/CrossPair
- Alternative approach (RAM-loaded module, concurrent STA):
  https://github.com/Th0rgal/qualcomm-airdrop — proven only on
  Motorola Razr 60 Ultra / WCN7851 as of 2026-12-05; its Gate 0
  criteria are a useful checklist even for this port.
