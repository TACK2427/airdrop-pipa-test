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

## Adapted patch — done 2026-12-05 (desk work, no device touched)

`patches/0001-nabu-crosspair-wifi-pipa.patch` (690 lines, 9 files,
522 insertions, 3 deletions) is the pipa adaptation of 0001. Original 0001
is kept unchanged for provenance.

- Fix 1 — `hdd_init_station_mode` wext hunk: context refreshed for pipa's
  3-argument `sme_set_vdev_ies_per_band(mac_handle, vdev_id, device_mode)`.
  The guarded `hdd_register_wext()` change itself is identical.
- Fix 2 — `hdd_start_all_adapters` SSR hunk: adapted to pipa's ref-counted
  `hdd_for_each_adapter_dev_held_safe(hdd_ctx, adapter, next_adapter,
  dbgid)` iterator (`dbgid = NET_DEV_HOLD_START_ALL_ADAPTERS`, in scope).
  The inserted injection-STA block now calls
  `hdd_adapter_dev_put_debug(adapter, dbgid)` before its `continue`, or
  the debug ref would leak on every SSR restart.
- Verified: `git apply --check` (strict, no fuzz) passes on a fresh copy
  of the pristine pipa qcacld 5.2.022.9 tree, and the patch applies fully
  (5 modified files + 4 new `*_frame_inject.*` files). Identifiers used by
  the new code (`hdd_get_conparam()`, `cds_get_conparam()`,
  `NET_DEV_HOLD_START_ALL_ADAPTERS`, `hdd_adapter_dev_put_debug`) were
  confirmed present in the pipa tree. Work record: local commits in
  `~/workspace/pipa-apply-test/` (pristine `0020d8a`, applied `e95b94a`).
- Still open: compile test (step 2 above). No runtime/device step is
  implied by this patch.

## Compile attempt — done 2026-12-05 (desk work, no device touched)

**Verdict: COMPILED.** The pipa-adapted patch builds into a complete
`wlan.ko` for arm64 against the public pipa kernel. This proves source/API
compatibility of the adapted patch with the public pipa sources. It does
not prove the module loads or runs on the shipped device (see caveats).

### Environment assembled for the build

- Compiler: AOSP clang **r450784d (14.0.6)**, fetched as a sparse checkout
  of `platform/prebuilts/clang/host/linux-x86` (branch `android13-release`)
  from android.googlesource.com; `CROSS_COMPILE=aarch64-linux-gnu-`
  (Ubuntu gcc/binutils 13.3) for binutils.
- Host tools: bc, bison, flex, and a locally built **Python 2.7.18**
  (the 4.19 Android kernel scripts shell out to `python`; the sha256 of
  the python.org tarball was verified before building it).
- Kernel: `~/workspace/pipa-kernel` configured with
  `pipa_user_defconfig`, out-of-tree output dir; `modules_prepare`
  succeeded with clang.
- Driver layout: patched `qcacld-3.0` (from the applied test tree,
  commit `e95b94a`) with pristine `qca-wifi-host-cmn` and `fw-api` as
  siblings under `drivers/staging/`, built as an external module with
  qcacld's own Makefile variables (`MODNAME=wlan`,
  `CONFIG_QCA_CLD_WLAN=m`, `CONFIG_QCA_CLD_WLAN_PROFILE=qca6390`).

### Result

- `wlan.ko`: ELF 64-bit LSB relocatable, ARM aarch64, 292,702,928 bytes
  (unstripped, with debug_info), sha256 prefix `82278b312522df0f`,
  `vermagic=4.19.157-perf-g77dc8e2290f3 SMP preempt mod_unload
  modversions aarch64` — matching the pipa-t-oss kernel commit.
- 519 object files built across qcacld-3.0 + qca-wifi-host-cmn.
- The patched code is verifiably inside the module: the new files
  `wlan_hdd_frame_inject.o` and `wma_frame_inject.o` compiled, and the
  CrossPair injection symbols are present in `wlan.ko`:
  `hdd_inject_open`, `hdd_inject_stop`, `hdd_inject_get_adapter`,
  `wma_inject_frame_via_vdev`, `wma_inject_set_rate`,
  `wlan_inject_drv_ops`. The adapted `wlan_hdd_main.o` (both fixed hunks)
  compiled and linked as part of the module.
- Final build log shows no errors and no modpost `undefined!` warnings.
  Build artefacts and full logs: `~/workspace/pipa-build-wlan/`
  (`build-attempt.sh`, `logs/01`–`08`).

### Deviations needed (config reconstruction, not source changes)

No source file — patched or pristine — was modified to make this build
pass. Three build-configuration gaps had to be closed, all attributable
to Xiaomi's non-public vendor build integration rather than to the
patch:

1. First attempt compiled with the wrong compiler (kbuild ignores the
   `CC` environment variable; it must be a make argument). GCC 13 then
   failed on pristine code (`-Werror=enum-int-mismatch` in
   `wlan_hdd_cfg80211.c`). With `CC=clang` passed correctly this class
   disappeared.
2. Pristine vendor code trips `-Werror=unused-but-set-variable` /
   `unused-variable` / `unused-function` under clang 14 in several
   files (e.g. `wlan_hdd_assoc.c`, `wlan_hdd_cfg80211.c`,
   `ol_htt_tx_api.h`). These three warnings were demoted with
   `KCFLAGS=-Wno-error=...`; real errors (type/API mismatches) were
   left as errors and none occurred in patched code.
3. Two config switches the vendor build supplies externally had to be
   provided: kernel `CONFIG_DEBUG_FS=y` (the public
   `pipa_user_defconfig` leaves it off; qcacld's qca6390 profile only
   enables `WLAN_DEBUGFS` — and with it the declaration of
   `hdd_debugfs_process_mib_stats()` — when the kernel has DEBUG_FS),
   and make variable `CONFIG_IPA=y` (the profile enables
   `IPA_OFFLOAD` from it; without it, pristine
   `qca-wifi-host-cmn/dp/wifi3.0/dp_main.c` references
   `IPA_TCL_DATA_RING_IDX` unconditionally while its definition is
   `IPA_OFFLOAD`-gated).

### What this does and does not establish

- Established: the adapted patch is **API-compatible** with pipa's
  public qcacld 5.2.022.9 / kernel 4.19.157 — the whole driver,
  including every patched file and both new frame-inject files,
  compiles and links into `wlan.ko`.
- Not established: loadability on the real device. The shipped
  HyperOS 2 (Android 14) kernel is a different, non-public build;
  vermagic/OGKI ABI matching against it is exactly where the nezha
  port failed, and nothing here tests that. Runtime behaviour of the
  monitor + injection-STA path over CNSS2/PCIe firmware also remains
  untested. Both still require the device owner's separate decision
  about bootloader unlock / root.
