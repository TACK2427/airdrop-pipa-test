# PIPA source recon — results (2026-12-05)

Desk recon only: public sources, no device access, nothing built or flashed.
All statements below were verified against the actual source trees listed.

## Sources located (exact)

| What | Where | Commit / version |
|---|---|---|
| Kernel | `MiCode/Xiaomi_Kernel_OpenSource` branch `pipa-t-oss` | `77dc8e2290f3f5f15861821564f68d30ea193449` (2023-05-16), Linux **4.19.157** |
| WLAN driver | `MiCode/vendor_qcom_opensource_wlan` branch `pipa-t-oss` | `dec1315f11743998f646d2d352c58a2644e68bdc` (2023-05-16); contains `qcacld-3.0/`, `qca-wifi-host-cmn/`, `fw-api/`, `utils/` |
| qcacld version | `qcacld-3.0/core/mac/inc/qwlan_version.h` | **5.2.022.9** (MAJOR 5 / MINOR 2 / PATCH 022 / BUILD 9) |

## Findings

1. **qcacld-3.0 is NOT in the pipa kernel tree.** `drivers/staging/` of
   `pipa-t-oss` contains no qcacld directory; the driver lives in the separate
   vendor WLAN repo above. Any build must combine both repos.
2. **The kernel side is CNSS2 / PCIe, as suspected.** `pipa_user_defconfig`:
   `CONFIG_CNSS2=y`, `CONFIG_CNSS2_QMI=y`, `CONFIG_CNSS_QCA6390=y`.
   Device tree: `arch/arm64/boot/dts/qcom/kona-mtp.dtsi` carries a
   `compatible = "qca,qca6390"` node. This is the structural difference from
   nabu (ICNSS/SNOC) and remains the main unknown for runtime behaviour.
3. **The pipa qcacld natively supports QCA6390**: its `Kbuild` has
   `CONFIG_CNSS_QCA6390` / `CONFIG_QCA_WIFI_QCA6390` paths.
4. **`FEATURE_MONITOR_MODE_SUPPORT` plumbing exists** in the pipa driver
   (Kbuild gates on `CONFIG_FEATURE_MONITOR_MODE_SUPPORT`), same feature the
   nabu patch builds on.

## Dry-run: nabu patch against pipa qcacld 5.2.022.9

`patches/0001-nabu-crosspair-wifi.patch` (9 files, 519 insertions, 3 deletions;
5 modified files + 4 new `*_frame_inject.*` files) was dry-run against the
pipa tree (`git apply --check` and GNU `patch --dry-run`):

- **8 of 9 files apply completely** (with line offsets only). All 5 files the
  patch modifies exist in the pipa tree; the 4 new frame-inject files are
  absent, as expected for new files.
- **1 file needs adaptation: `core/hdd/src/wlan_hdd_main.c`** (11 hunks):
  - Hunk at `hdd_init_station_mode` (wext registration guard): context
    mismatch only. In pipa, `sme_set_vdev_ies_per_band()` takes an extra
    argument, so the context line differs; the target lines
    (`hdd_roam_profile_init()` / `hdd_register_wext()`) are identical and
    adjacent. A context refresh fixes this hunk.
  - Hunk at `hdd_start_all_adapters` (SSR injection-STA restore): real code
    divergence. Pipa uses the ref-counted iterator
    `hdd_for_each_adapter_dev_held_safe()` with
    `hdd_adapter_dev_put_debug()` before `continue`, where nabu's base used
    plain `hdd_for_each_adapter`. The inserted block must release the debug
    ref (`hdd_adapter_dev_put_debug(adapter, dbgid)`) before its `continue`,
    or it will leak the reference on every SSR restart.
  - The other 9 hunks of this file apply (offsets up to ~264 lines, 2 with
    fuzz under GNU patch).

## What this does and does not establish

- Established: the correct pipa sources exist publicly, their exact versions,
  and that the nabu patch is **close to portable at source level** — the
  remaining patch work is one context refresh plus one iterator adaptation,
  not a redesign.
- Not established: whether the patched driver compiles (needs the Android 13
  kernel build environment and the HyperOS-era vendor config, which is not
  public — `pipa-t-oss` is the Android 13 generation while the shipped device
  runs HyperOS 2 / Android 14), whether CNSS2/PCIe firmware accepts the
  monitor/injection path at runtime, and anything about the shipped device's
  current kernel (no `pipa-u-oss` branch exists).

## Next steps (desk work, still no device decision needed)

1. Produce an adapted `patches/0002-...` (or a pipa variant of 0001) with the
   two `wlan_hdd_main.c` fixes above.
2. Attempt a compile of the patched qcacld module against the `pipa-t-oss`
   kernel in a container/VM (compile-only; proves API compatibility, not
   runtime behaviour).
3. Runtime questions (Gate 0-style probes, flashing) remain blocked on the
   device owner's separate decision about bootloader unlock / root.
