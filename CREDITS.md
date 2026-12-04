# Credits

- **Kuugo2002** — the `HyperOS1` nabu kernel and its build scripts:
  <https://github.com/Kuugo2002/xiaomi_kernel_nabu>.
- **RenzVillegas24 / CrossPair contributors** — the raphael monitor/injection
  implementation, Android app, and Owly integration:
  <https://github.com/RenzVillegas24/kernel_xiaomi_raphael>,
  <https://github.com/RenzVillegas24/CrossPair>,
  <https://github.com/RenzVillegas24/owly>.
- **ex18a** — the WCN3990 monitor/injection design credited by CrossPair:
  <https://github.com/ex18a/qcacld-monitor-injection>.
- **Linux, Qualcomm/The Linux Foundation, and other kernel contributors** —
  the existing driver, management TX, radiotap, and kernel infrastructure.
- **Magisk contributors** — the boot-image tooling used by the local repack
  workflow: <https://github.com/topjohnwu/Magisk>.
- **Android Open Source Project** — boot-image and AVB tools/specifications.

The nabu adaptation retains the original patch's relevant design while using
the target APIs and adding lifecycle/input-validation checks. Exact revisions
are in [sources.lock.json](sources.lock.json). Upstream source notices remain
in place; this repository does not include proprietary firmware or boot images.
